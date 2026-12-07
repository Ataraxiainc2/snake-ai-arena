"""Builds the Snake Battle Royale ROM for ISSAGAMDROID (EmuGaMind's console of its own games).

    py -3.15 tools/make_rom.py                      # build/rom/snake_battle_royale.gdr and .7z (android-arm64)
    py -3.15 tools/make_rom.py --target pc          # build/rom/pc/: the same files, for tests/game_harness

The ROM holds the game module (game.so: engine, loader, screens), the tactics bundle the game plays offline
(tactics/tactics-android-arm64.so), its manifest (tactics/manifest.json, with the time it was built) and game.cfg
(the bundle's name and the manifest URL the game checks for newer tactics at launch).

A .gdr file ("ISSAGDR1"), little-endian: the magic, a u32 file count, then per file its name length (u32), name,
offset (u64), size (u64) and CRC-32 (u32), then the files' bytes. ISSAGAMDROID unpacks it read-only and loads game.so.
What is published is the .7z (ISSAR0W5/android/snake_battle_royale.7z): the .gdr alone inside, LZMA2 at its strongest,
about a quarter of its size; EmuGaMind unpacks it as it does every console's .7z and hands the .gdr to the core.
"""

from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build as builder  # noqa: E402
import sbr_build  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
MAGIC = b"ISSAGDR1"
# Where the tactics workflow publishes (.github/workflows/bundle.yml).
DEFAULT_MANIFEST = "https://github.com/Ataraxiainc2/snake-ai-arena/releases/download/tactics-latest/manifest.json"


def commit() -> str:
    r = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "HEAD"], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def manifest(bundle: Path) -> dict:
    data = bundle.read_bytes()
    tactics = json.loads(Path(str(bundle) + ".json").read_text(encoding="utf-8"))
    return {
        "commit": commit(),
        "built": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
        "bundles": {bundle.name: {"sha256": hashlib.sha256(data).hexdigest(), "bytes": len(data), "tactics": tactics}},
    }


def pack(files: dict[str, bytes], out: Path) -> None:
    names = sorted(files)
    table = 8 + 4 + sum(4 + len(n.encode()) + 8 + 8 + 4 for n in names)
    head = bytearray(MAGIC + struct.pack("<I", len(names)))
    offset = table
    for n in names:
        raw = n.encode()
        head += struct.pack("<I", len(raw)) + raw + struct.pack("<QQI", offset, len(files[n]), zlib.crc32(files[n]))
        offset += len(files[n])
    assert len(head) == table
    tmp = out.with_suffix(".part")
    with open(tmp, "wb") as f:
        f.write(head)
        for n in names:
            f.write(files[n])
    os.replace(tmp, out)


def seven_zip(rom: Path) -> Path:
    """The published file: `rom` alone in a .7z, LZMA2 at its strongest (64 MB dictionary, solid)."""
    exe = shutil.which("7z") or r"C:\Program Files\7-Zip\7z.exe"
    out = rom.with_suffix(".7z")
    out.unlink(missing_ok=True)
    subprocess.run([exe, "a", "-t7z", "-m0=LZMA2", "-mx9", "-md=64m", "-ms=on", "-bso0", "-bsp0", str(out), str(rom)],
                   check=True)
    return out


def strip(path: Path) -> bytes:
    tool = next((builder.ndk() / "toolchains/llvm/prebuilt").glob("*/bin/llvm-strip*"))
    stripped = path.with_name(path.name + ".stripped")
    subprocess.run([str(tool), "--strip-unneeded", "-o", str(stripped), str(path)], check=True)
    data = stripped.read_bytes()
    stripped.unlink()
    return data


def main(argv) -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--target", default="android-arm64", choices=["android-arm64", "pc"])
    ap.add_argument("--manifest-url", default=DEFAULT_MANIFEST)
    a = ap.parse_args(argv)
    if builder.main(["--target", a.target, "--no-bundle"]) != 0:
        return 1
    ext = sbr_build.TARGETS[a.target]["ext"]
    name = "tactics-android-arm64.so" if a.target == "android-arm64" else "tactics" + ext
    bundles = ROOT / "build" / "bundles" / ("" if a.target == "pc" else a.target)
    bundle = bundles / name
    if sbr_build.build([ROOT.parent / "tactics" / "cpp"], a.target, bundle, ROOT / "build" / "cache", os.cpu_count() or 4) != 0:
        return 1
    files = {
        "game.cfg": f"# Snake Battle Royale\nbundle={name}\nmanifest_url={a.manifest_url}\n".encode(),
        f"tactics/{name}": bundle.read_bytes(),
        "tactics/manifest.json": json.dumps(manifest(bundle), indent=1).encode(),
    }
    out = ROOT / "build" / "rom"
    if a.target == "pc":
        stage = out / "pc"
        for n, data in files.items():
            (stage / n).parent.mkdir(parents=True, exist_ok=True)
            (stage / n).write_bytes(data)
        print(f"{stage}: {', '.join(sorted(files))}")
        return 0
    files["game.so"] = strip(ROOT / "build" / a.target / "game.so")
    out.mkdir(parents=True, exist_ok=True)
    rom = out / "snake_battle_royale.gdr"
    pack(files, rom)
    for f in (rom, seven_zip(rom)):
        data = f.read_bytes()
        print(f"{f}: {len(data):,} bytes, md5 {hashlib.md5(data).hexdigest()}, crc32 {zlib.crc32(data):08x}")
    for n in sorted(files):
        print(f"  {n}: {len(files[n]):,} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
