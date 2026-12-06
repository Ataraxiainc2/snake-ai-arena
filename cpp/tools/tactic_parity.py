"""Tactic parity: plays the same game with a C++ tactic (../tactics/cpp/X.cpp) and its Kotlin original (X.kt) and compares the
digest lines of `bench --fill-loaded --no-time-limit --seed S --digest N`: every snake plays that one tactic. With
--all, one game with all the tactics together (the bundle's tactics in file name order, as the Kotlin loader).

    py -3.15 tools/tactic_parity.py --kotlin <launcher> [--kotlin-tactics ../tactics/kt]
                                    [--only NAME ...] [--all] [--boards 400,50,20] [--first-diff]

The Kotlin bench loads every .kt file in <cwd>/tactics/kt, so each Kotlin run gets a scratch folder holding only
the files of that run. The Kotlin arena on the organizer's PC runs only with the organizer's key: pass --kotlin only
when the organizer runs this (or allowed it).

--first-diff: on a board whose digests differ, both sides are run again with a digest every turn from turn 1, and the
first turn whose state differs is printed.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BOARDS = {
    "400": ["--snakes", "400", "--cells", "390x180"],
    "50": ["--snakes", "50", "--cells", "195x90"],
    "20": ["--snakes", "20", "--cells", "40x30", "--warmup", "1500", "--ticks", "1500"],
    "120": ["--snakes", "120", "--cells", "120x60", "--warmup", "3000"],
    # long and crowded: scores pass 300 (rivals' bodies kill) and snakes starve, die and respawn many times
    "20L": ["--snakes", "20", "--cells", "40x30", "--warmup", "1500", "--ticks", "8500"],
}


def digests(text: str):
    return [l.strip() for l in text.splitlines() if l.startswith("digest turn")]


def run(cmd, cwd=None, shell=False):
    p = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, shell=shell)
    if p.returncode != 0 or not digests(p.stdout):
        print((p.stdout[-1500:] + p.stderr[-1500:]).rstrip())
    return p.stdout


def cpp(sbr: str, bundle: Path, args, threads: int):
    return run([sbr, "bench", "--bundle", str(bundle), "--fill-loaded", "--threads", str(threads)] + args, cwd=ROOT)


def kotlin(launcher: str, folder: Path, args):
    quoted = " ".join(args)
    return run(f'"{launcher}" bench --fill-loaded {quoted}', cwd=folder, shell=True)


def build_bundle(files, out: Path) -> bool:
    p = subprocess.run([sys.executable, str(ROOT / "tools/sbr_build.py"), "--target", "pc", "--out", str(out)]
                       + [str(f) for f in files], capture_output=True, text=True)
    if p.returncode != 0:
        print(p.stdout[-1500:] + p.stderr[-1500:])
    return p.returncode == 0


def first_diff(sbr, bundle, launcher, folder, args):
    """Both sides again from turn 1 with a digest every turn: the first turn that differs."""
    warm = ["--warmup", "0"]
    ticks = 2500
    rest = []
    skip = False
    for i, a in enumerate(args):
        if skip:
            skip = False
            continue
        if a in ("--warmup", "--digest"):
            skip = True
            continue
        if a == "--ticks":
            ticks = int(args[i + 1])
            skip = True
            continue
        rest.append(a)
    total = ticks + int(dict(zip(args, args[1:])).get("--warmup", 2000))
    full = rest + warm + ["--ticks", str(total), "--digest", "1"]
    c = digests(cpp(sbr, bundle, full, 1))
    k = digests(kotlin(launcher, folder, full))
    for x, y in zip(c, k):
        if x != y:
            return f"first different state after {x.split()[2]}: c++ {x.split(' ', 3)[3]} / kotlin {y.split(' ', 3)[3]}"
    return f"no difference in {min(len(c), len(k))} turns (c++ {len(c)} lines, kotlin {len(k)})"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sbr", default=str(ROOT / "build" / "pc" / ("sbr.exe" if os.name == "nt" else "sbr")))
    ap.add_argument("--kotlin", required=True, help="the Kotlin arena's launcher (organizer only)")
    ap.add_argument("--kotlin-tactics", default=str(ROOT.parent / "tactics" / "kt"))
    ap.add_argument("--only", nargs="*", default=[], help="tactic names (file stems); default: every tactics/cpp/*.cpp")
    ap.add_argument("--all", action="store_true", help="one game with all the tactics together instead")
    ap.add_argument("--boards", default="400,50,20")
    ap.add_argument("--seed", default="7")
    ap.add_argument("--threads", type=int, default=1, help="C++ decide threads (the digests must not depend on it)")
    ap.add_argument("--budget-us", default="", help="time budget per call on both sides; large = no clock ever runs out")
    ap.add_argument("--first-diff", action="store_true")
    ap.add_argument("--work", default=str(Path(tempfile.gettempdir()) / "sbr_tactic_parity"))
    a = ap.parse_args()
    work = Path(a.work)
    names = a.only or sorted((f.stem for f in (ROOT.parent / "tactics" / "cpp").glob("*.cpp")))
    groups = [("all %d together" % len(names), names)] if a.all else [(n, [n]) for n in names]
    bad = 0
    for label, group in groups:
        key = "_all" if a.all else group[0]
        folder = work / key
        shutil.rmtree(folder, ignore_errors=True)
        (folder / "tactics" / "kt").mkdir(parents=True)
        for n in group:
            shutil.copyfile(Path(a.kotlin_tactics) / f"{n}.kt", folder / "tactics" / "kt" / f"{n}.kt")
        bundle = folder / "tactics.dll"
        if not build_bundle([ROOT.parent / "tactics" / "cpp" / f"{n}.cpp" for n in group], bundle):
            bad += 1
            continue
        for b in a.boards.split(","):
            args = ["--no-time-limit", "--seed", a.seed, "--digest", "100"] + BOARDS[b]
            if a.budget_us:
                args += ["--budget-us", a.budget_us]
            c = digests(cpp(a.sbr, bundle, args, a.threads))
            k = digests(kotlin(a.kotlin, folder, args))
            same = bool(c) and c == k
            bad += not same
            print(f"{'same' if same else 'DIFFERENT':9s} {label:40s} {b:>3s} snakes  {len(c)}/{len(k)} lines  "
                  f"last c++: {c[-1] if c else '-'}  kotlin: {k[-1] if k else '-'}", flush=True)
            if not same and a.first_diff:
                print("          " + first_diff(a.sbr, bundle, a.kotlin, folder, args), flush=True)
    print("all identical" if bad == 0 else f"{bad} run(s) differ")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
