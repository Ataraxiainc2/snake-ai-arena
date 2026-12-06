"""Digest parity: runs `bench --no-files --no-time-limit --seed 7 --digest 100` on several boards with this PC's
build (1 thread and all threads), optionally on an Android phone over adb, and optionally with the Kotlin arena, and
compares every digest line.

    py -3.15 tools/parity.py [--adb] [--kotlin "path/to/snake-arena-kotlin.bat" --kotlin-cwd D:/SC/PYGAMES] [--dqn]

The Kotlin arena on the organizer's PC runs only with the organizer's key: pass --kotlin only when the organizer
runs this (or allowed it).
"""
import argparse
import os
import re
import shlex
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE = ["bench", "--no-files", "--no-time-limit", "--seed", "7", "--digest", "100"]
BOARDS = {
    "400 snakes 390x180 (default)": [],
    "50 snakes 195x90": ["--snakes", "50", "--cells", "195x90"],
    "20 snakes 40x30": ["--snakes", "20", "--cells", "40x30", "--warmup", "1500", "--ticks", "1500"],
    "120 snakes 120x60": ["--snakes", "120", "--cells", "120x60", "--warmup", "3000"],
}
DQN_BOARDS = {
    "100 snakes 120x80, 40 DQN": ["--snakes", "100", "--cells", "120x80", "--dqn", "40", "--warmup", "1500"],
}
PHONE_DIR = "/data/local/tmp/sbr_phase1"


def digests(text: str):
    return [l.strip() for l in text.splitlines() if l.startswith("digest turn")]


def run(cmd, cwd=None, shell=False):
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, shell=shell)
    if p.returncode != 0:
        print(p.stdout[-800:] + p.stderr[-800:])
    return p.stdout


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sbr", default=str(ROOT / "build" / "pc" / ("sbr.exe" if os.name == "nt" else "sbr")))
    ap.add_argument("--adb", action="store_true", help="also run the android-arm64 build on the phone")
    ap.add_argument("--adb-exe", default=str(Path.home() / "AppData/Local/Android/Sdk/platform-tools/adb.exe"))
    ap.add_argument("--kotlin", help="the Kotlin arena's launcher (organizer only)")
    ap.add_argument("--kotlin-cwd", default="D:/SC/PYGAMES")
    ap.add_argument("--dqn", action="store_true", help="also boards with DQN snakes")
    a = ap.parse_args()
    boards = dict(BOARDS, **(DQN_BOARDS if a.dqn else {}))
    if a.adb:
        env = dict(os.environ, MSYS_NO_PATHCONV="1")
        subprocess.run([a.adb_exe, "shell", f"mkdir -p {PHONE_DIR}/build/bundles"], check=True, env=env)
        subprocess.run([a.adb_exe, "push", str(ROOT / "build/android-arm64/sbr"), f"{PHONE_DIR}/sbr"], check=True,
                       env=env, capture_output=True)
        subprocess.run([a.adb_exe, "push", str(ROOT / "build/bundles/android-arm64/reference.so"),
                        f"{PHONE_DIR}/build/bundles/reference.so"], check=True, env=env, capture_output=True)
    bad = 0
    for name, extra in boards.items():
        args = BASE + extra
        cols = {"pc 1 thread": digests(run([a.sbr] + args + ["--threads", "1"], cwd=ROOT)),
                f"pc {os.cpu_count()} threads": digests(run([a.sbr] + args + ["--threads", str(os.cpu_count())],
                                                            cwd=ROOT))}
        if a.adb:
            cmd = f"chmod 755 {PHONE_DIR}/sbr && cd {PHONE_DIR} && ./sbr {' '.join(args)} --threads 8"
            cols["phone arm64 8 threads"] = digests(run([a.adb_exe, "shell", cmd]))
        if a.kotlin:
            cols["kotlin"] = digests(run(f'"{a.kotlin}" {" ".join(shlex.quote(x) for x in args)}',
                                         cwd=a.kotlin_cwd, shell=True))
        ref = cols["pc 1 thread"]
        same = all(v == ref and v for v in cols.values())
        bad += not same
        print(f"== {name}: {' '.join(args)}")
        for k, v in cols.items():
            mark = "same" if v == ref and v else "DIFFERENT"
            print(f"   {k:24s} {len(v):3d} lines, last: {v[-1] if v else '-'}  [{mark}]")
        if not same:
            for k, v in cols.items():
                for i, (x, y) in enumerate(zip(ref, v)):
                    if x != y:
                        print(f"   first difference ({k}): {y}  vs  {x}")
                        break
    print("all columns identical" if bad == 0 else f"{bad} board(s) differ")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
