"""Builds a tactics bundle: one shared library with every checked tactic and a plain C entry table (sbr_bundle.h).

    py -3.15 tools/sbr_build.py --target pc --out build/bundles/reference.dll reference
    py -3.15 tools/sbr_build.py --target android-arm64 --out build/bundles/tactics-arm64.so tactics

Each tactic file is checked (tools/checker, cached by sha256), its instrumented source wrapped in a namespace of its
own and compiled to an object cached by the hash of what went in; so after the first build only changed tactics are
checked and compiled, and the bundle is linked again only when one of them changed. A manifest (<out>.json) lists
what the bundle holds.
Targets: pc (Windows x64, clang + MSVC libraries), linux-x86_64, android-arm64, android-x86_64.
"""

from __future__ import annotations

import argparse
import concurrent.futures as cf
import glob
import hashlib
import json
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "checker"))
import sbr_check  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
INCLUDE = ROOT / "include"
RUNTIME = ROOT / "runtime"

# Safe-subset code generation: no undefined behaviour left to the optimizer, the same float results everywhere.
COMMON = ["-std=c++20", "-O2", "-fwrapv", "-ffp-contract=off", "-fno-fast-math", "-ftrivial-auto-var-init=zero",
          "-fno-strict-aliasing", "-fvisibility=hidden", "-Werror=return-type", "-Werror=return-stack-address",
          "-Wno-unused-variable", "-Wno-unused-private-field", "-Wno-unused-function", "-Wno-unused-parameter",
          "-Wno-shadow", "-I", str(INCLUDE), "-I", str(RUNTIME)]

TARGETS = {
    "pc": {"triple": "x86_64-pc-windows-msvc", "ext": ".dll",
           "cflags": ["-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH", "-fms-runtime-lib=dll"],
           "lflags": ["-fuse-ld=link", "-shared"], "msvc": True},
    "linux-x86_64": {"triple": "x86_64-linux-gnu", "ext": ".so", "cflags": ["-fPIC"],
                     "lflags": ["-shared", "-static-libstdc++", "-static-libgcc"]},
    "android-arm64": {"triple": "aarch64-linux-android29", "ext": ".so", "cflags": ["-fPIC"],
                      "lflags": ["-shared", "-static-libstdc++", "-Wl,-z,max-page-size=16384"]},
    "android-x86_64": {"triple": "x86_64-linux-android29", "ext": ".so", "cflags": ["-fPIC"],
                       "lflags": ["-shared", "-static-libstdc++", "-Wl,-z,max-page-size=16384"]},
}


def msvc_env(cache: Path) -> dict:
    """The environment vcvars64.bat sets (INCLUDE, LIB, PATH), cached."""
    f = cache / "msvc_env.json"
    if f.exists():
        return json.loads(f.read_text(encoding="utf-8"))
    vcvars = os.environ.get("SBR_VCVARS")
    if not vcvars:
        found = sorted(glob.glob("C:/Program Files/Microsoft Visual Studio/*/*/VC/Auxiliary/Build/vcvars64.bat"))
        if not found:
            sys.exit("vcvars64.bat not found: set SBR_VCVARS")
        vcvars = found[-1]
    out = subprocess.run(f'cmd /c ""{vcvars}" >nul 2>&1 && set"', capture_output=True, shell=True, text=True).stdout
    env = dict(line.split("=", 1) for line in out.splitlines() if "=" in line)
    cache.mkdir(parents=True, exist_ok=True)
    f.write_text(json.dumps(env), encoding="utf-8")
    return env


def compiler(target: str) -> str:
    if os.environ.get("SBR_CXX"):
        return os.environ["SBR_CXX"]
    if target == "linux-x86_64" and os.name != "nt":
        return "clang++"
    return sbr_check.find_clang()


def run(cmd, env):
    p = subprocess.run(cmd, capture_output=True, text=True, env=env)
    if p.returncode != 0:
        raise RuntimeError(" ".join(cmd) + "\n" + p.stdout + p.stderr)


def tactic_unit(r: sbr_check.Result) -> str:
    ns = f"sbr_t_{r.sha256[:16]}"
    body = r.instrumented.replace('#include "snake_api.h"', "", 1)
    # the tactic sees only snake_api.h, as when it was checked; <new> comes after it
    return (f'#include "snake_api.h"\nnamespace {ns} {{\n#line 1 "{r.name}.cpp"\n{body}\n}}\n'
            f"#include <new>\nnamespace sbr_gen {{\n"
            f"::sapi::SnakeTactic* make_{r.sha256[:16]}(void* m) {{ return new (m) ::{ns}::{r.cls}(); }}\n"
            f"extern const long long size_{r.sha256[:16]} = sizeof(::{ns}::{r.cls});\n}}\n")


def c_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def bundle_main(results) -> str:
    out = ['#include "sbr_runtime.h"', "namespace sbr_gen {"]
    for r in results:
        k = r.sha256[:16]
        out.append(f"::sapi::SnakeTactic* make_{k}(void*);\nextern const long long size_{k};")
    out.append("}")
    for r in results:
        k = r.sha256[:16]
        out.append(f"static void* create_{k}(SbrCall* c) {{ return sbr_rt::create(c, sbr_gen::size_{k}, sbr_gen::make_{k}); }}")
    rows = [f"    {{{c_str(r.name)}, {c_str(r.sha256)}, {r.chars}, create_{r.sha256[:16]}, sbr_rt::destroy, sbr_rt::decide, sbr_rt::memory}},"
            for r in results]
    out.append("static const SbrTactic TACTICS[] = {\n" + "\n".join(rows or ["    {nullptr, nullptr, 0, nullptr, nullptr, nullptr, nullptr},"]) + "\n};")
    out.append(f"static const SbrBundle BUNDLE = {{SBR_BUNDLE_ABI, SAPI_VERSION, {len(results)}, TACTICS}};")
    out.append("SBR_EXPORT const SbrBundle* sbr_bundle(void) { return &BUNDLE; }")
    return "\n".join(out) + "\n"


def tactic_files(paths):
    files = []
    for p in paths:
        p = Path(p)
        # by file name, case-sensitive (the Kotlin loader's order: snakes are created in this order)
        files += sorted(p.glob("*.cpp"), key=lambda f: f.name) if p.is_dir() else [p]
    return files


def build(paths, target: str, out: Path, cache: Path, jobs: int, quiet=False) -> int:
    t = TARGETS[target]
    env = dict(os.environ)
    if t.get("msvc"):
        # the caller's temp folders stay: the cached ones may not be writable from this process (LNK1104)
        env.update({k: v for k, v in msvc_env(cache).items() if k.upper() not in ("TMP", "TEMP")})
    cxx = compiler(target)
    flags = COMMON + [f"--target={t['triple']}"] + t["cflags"]
    flag_hash = hashlib.sha256((cxx + " ".join(flags)).encode()).hexdigest()[:16]
    objdir = cache / "obj" / target
    objdir.mkdir(parents=True, exist_ok=True)
    gendir = cache / "gen"
    gendir.mkdir(parents=True, exist_ok=True)

    files = tactic_files(paths)
    results, failed = [], 0
    with cf.ThreadPoolExecutor(jobs) as ex:
        checked = list(ex.map(lambda f: sbr_check.check(f, cache / "check"), files))
    names = set()
    for f, r in zip(files, checked):
        if not r.ok:
            failed += 1
            print(f"FAIL {f}")
            for x in r.reasons:
                print("   " + x.replace("\n", "\n   "))
        elif r.name in names:
            failed += 1
            print(f"FAIL {f}: another file has the name {r.name}")
        else:
            names.add(r.name)
            results.append(r)
            if not quiet:
                print(f"PASS {f} ({r.chars} chars)")

    def obj_for(src_text: str, stem: str) -> Path:
        key = hashlib.sha256((src_text + flag_hash + (INCLUDE / "snake_api.h").read_text(encoding="utf-8") +
                              (INCLUDE / "sbr_bundle.h").read_text(encoding="utf-8") +
                              (RUNTIME / "sbr_runtime.h").read_text(encoding="utf-8")).encode()).hexdigest()[:24]
        obj = objdir / f"{stem}-{key}.o"
        if not obj.exists():
            src = gendir / f"{stem}-{key}.cpp"
            src.write_text(src_text, encoding="utf-8", newline="\n")
            tmp = obj.with_suffix(".tmp")
            run([cxx] + flags + ["-c", str(src), "-o", str(tmp)], env)
            os.replace(tmp, obj)
        return obj

    jobs_list = [(tactic_unit(r), r.sha256[:16]) for r in results]
    jobs_list.append(((RUNTIME / "sbr_runtime.cpp").read_text(encoding="utf-8"), "runtime"))
    jobs_list.append((bundle_main(results), "main"))
    errors = []

    def compile_one(job):
        try:
            return obj_for(*job)
        except RuntimeError as e:
            errors.append(str(e))
            return None

    with cf.ThreadPoolExecutor(jobs) as ex:
        objs = list(ex.map(compile_one, jobs_list))
    if errors:
        print("COMPILE ERROR (a checked tactic must always compile: report it)\n" + "\n".join(errors[:3]))
        return 2
    out.parent.mkdir(parents=True, exist_ok=True)
    # nothing changed (the same objects, each named by what went into it): the bundle is not linked again
    link = [cxx, f"--target={t['triple']}"] + t["lflags"] + [str(o) for o in objs]
    inputs = hashlib.sha256(" ".join(link).encode()).hexdigest()
    stamp = out.with_suffix(out.suffix + ".inputs")
    listing = out.with_suffix(out.suffix + ".json")
    if out.exists() and listing.exists() and stamp.exists() and stamp.read_text(encoding="utf-8") == inputs:
        print(f"bundle {out} ({target}): {len(results)} tactics, {failed} rejected, unchanged")
        return 1 if failed else 0
    tmp = out.with_name(out.stem + ".tmp" + out.suffix)
    run(link + ["-o", str(tmp)], env)
    os.replace(tmp, out)
    for junk in (".tmp.lib", ".tmp.exp", ".tmp.pdb"):
        p = out.with_name(out.stem + junk)
        if p.exists():
            p.unlink()
    manifest = {"api": 1, "abi": 1, "target": target, "file": out.name,
                "sha256": hashlib.sha256(out.read_bytes()).hexdigest(),
                "tactics": [{"name": r.name, "sha256": r.sha256, "chars": r.chars} for r in results]}
    listing.write_text(json.dumps(manifest, indent=1) + "\n", encoding="utf-8")
    stamp.write_text(inputs, encoding="utf-8")
    print(f"bundle {out} ({target}): {len(results)} tactics, {failed} rejected")
    return 1 if failed else 0


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("paths", nargs="+", help="tactic files or folders of them")
    ap.add_argument("--target", default="pc", choices=sorted(TARGETS))
    ap.add_argument("--out", required=True)
    ap.add_argument("--cache", default=str(ROOT / "build" / "cache"))
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args(argv)
    return build(a.paths, a.target, Path(a.out), Path(a.cache), a.jobs, a.quiet)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
