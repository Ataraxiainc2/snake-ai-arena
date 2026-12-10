"""Checker test: every file in tests/bad_tactics/rejected must be refused by the checker for the reason its
`// expect:` line names; every file in tests/bad_tactics/contained passes the checker but must be stopped at run time
(`sbr check` reports the expected fault); the reference ports, the tactics in ../tactics/cpp/ and the example of
../tactics/cpp/rules_cpp.txt must pass; and in a real game a tactic that never
returns is cut off at its fuel budget and loses only its turn.

    py -3.15 tests/test_checker.py [--sbr build/pc/sbr.exe]
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BAD = ROOT / "tests" / "bad_tactics"
PY = [sys.executable]


def expect_of(f: Path) -> str:
    m = re.match(r"// expect: (.+)", f.read_text(encoding="utf-8").splitlines()[0])
    assert m, f"{f.name}: first line must be // expect: ..."
    return m.group(1).strip()


def checker(files, cache):
    p = subprocess.run(PY + [str(ROOT / "tools/checker/sbr_check.py"), "--cache", cache] + [str(f) for f in files],
                       cwd=ROOT, capture_output=True, text=True)
    blocks, cur = {}, None
    for line in p.stdout.splitlines():
        m = re.match(r"(PASS|FAIL) (\S+)", line)
        if m:
            cur = Path(m.group(2)).name
            blocks[cur] = [m.group(1)]
        elif cur:
            blocks[cur].append(line.strip())
    return blocks


def main() -> int:
    ap = argparse.ArgumentParser()
    exe = "sbr.exe" if os.name == "nt" else "sbr"
    ap.add_argument("--sbr", default=str(ROOT / "build" / ("pc" if os.name == "nt" else "linux-x86_64") / exe))
    a = ap.parse_args()
    failures = []
    with tempfile.TemporaryDirectory() as cache:
        rejected = sorted((BAD / "rejected").glob("*.cpp"))
        got = checker(rejected, cache)
        for f in rejected:
            want, b = expect_of(f), got.get(f.name, ["MISSING"])
            ok = b[0] == "FAIL" and any(want in r for r in b[1:])
            print(f"{'ok  ' if ok else 'BAD '} rejected  {f.name}: {b[1] if len(b) > 1 else b[0]}")
            if not ok:
                failures.append(f"{f.name}: wanted FAIL with '{want}', got {b}")

        refs = sorted((ROOT / "reference").glob("*.cpp")) + sorted((ROOT.parent / "tactics" / "cpp").glob("*.cpp"))
        # the one example tactic of ../tactics/cpp/rules_cpp.txt (section 8, up to the next section's title)
        rules = (ROOT.parent / "tactics" / "cpp" / "rules_cpp.txt").read_text(encoding="utf-8")
        example = Path(cache) / "Rules_Example.cpp"
        section = rules.split("8. ONE COMPLETE EXAMPLE", 1)[1].split("\n", 1)[1]
        example.write_text(re.split(r"\n\d+\. [A-Z]", section, maxsplit=1)[0], encoding="utf-8")
        refs.append(example)
        contained = sorted((BAD / "contained").glob("*.cpp"))
        got = checker(refs + contained, cache)
        for f in refs + contained:
            ok = got.get(f.name, ["MISSING"])[0] == "PASS"
            print(f"{'ok  ' if ok else 'BAD '} accepted  {f.name}")
            if not ok:
                failures.append(f"{f.name}: the checker should accept it: {got.get(f.name)}")

    # run time: sbr check builds a bundle of the files and runs each tactic on 216 positions and a crowd
    p = subprocess.run([a.sbr, "check"] + [str(f.relative_to(ROOT)) for f in contained], cwd=ROOT,
                       capture_output=True, text=True)
    lines = {m.group(2): line for line in p.stdout.splitlines() if (m := re.match(r"(PASS|FAIL) (\S+)\.cpp:", line))}
    for f in contained:
        want, line = expect_of(f), lines.get(f.stem, "MISSING")
        ok = line.startswith("PASS") if want == "PASS" else line.startswith("FAIL") and want in line
        tail = line[line.rfind("FAIL"):] if "FAIL" in line else line[:4]
        print(f"{'ok  ' if ok else 'BAD '} contained {f.name}: {tail}")
        if not ok:
            failures.append(f"{f.name}: wanted '{want}', got: {line}")

    # in a game: the endless loop is cut off every turn, played at random, and the game goes on
    out = ROOT / "build" / "test" / ("contained.dll" if os.name == "nt" else "contained.so")
    target = "pc" if os.name == "nt" else "linux-x86_64"
    subprocess.run(PY + [str(ROOT / "tools/sbr_build.py"), "--quiet", "--target", target, "--out", str(out),
                         str(BAD / "contained/infinite_loop.cpp"), str(BAD / "contained/out_of_bounds.cpp")],
                   cwd=ROOT, check=True)
    p = subprocess.run([a.sbr, "bench", "--bundle", str(out), "--snakes", "40", "--cells", "80x50", "--warmup", "20",
                        "--ticks", "100", "--threads", "4"], cwd=ROOT, capture_output=True, text=True)
    print("\n".join("     " + l for l in p.stdout.splitlines()))
    loop = next((l for l in p.stdout.splitlines() if l.rstrip().endswith("infinite_loop x1")), "")
    oob = next((l for l in p.stdout.splitlines() if l.rstrip().endswith("out_of_bounds x1")), "")
    m1 = re.search(r"(\d+) timeouts", loop)
    m2 = re.search(r"(\d+) errors", oob)
    ok = p.returncode == 0 and "per turn:" in p.stdout and m1 and int(m1.group(1)) > 0 and m2 and int(m2.group(1)) > 0
    print(f"{'ok  ' if ok else 'BAD '} in a game: endless loop cut off ({m1.group(1) if m1 else '?'} timeouts), "
          f"out-of-bounds index stopped ({m2.group(1) if m2 else '?'} errors), game finished")
    if not ok:
        failures.append("game with contained tactics: " + p.stdout[-500:] + p.stderr[-500:])

    print(f"\n{len(failures)} failure(s)" if failures else "\nall checker tests passed")
    for x in failures:
        print("  " + x)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
