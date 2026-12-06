"""Builds the engine and the runner with CMake + Ninja, then the reference bundle, for one target.

    py -3.15 tools/build.py                       # pc: build/pc/sbr.exe + build/bundles/reference.dll
    py -3.15 tools/build.py --target android-arm64  # build/android-arm64/sbr + build/bundles/android-arm64/reference.so

pc uses the NDK's clang targeting MSVC (vcvars64 for its headers and libraries, -fuse-ld=link); android-* use the
NDK's CMake toolchain; linux-x86_64 the system clang.
"""

from __future__ import annotations

import argparse
import glob
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import sbr_build  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]


def sdk() -> Path:
    return Path(os.environ.get("ANDROID_SDK_ROOT", os.environ.get("ANDROID_HOME", Path.home() / "AppData/Local/Android/Sdk")))


def ndk() -> Path:
    if os.environ.get("ANDROID_NDK_ROOT"):
        return Path(os.environ["ANDROID_NDK_ROOT"])
    return Path(sorted(glob.glob(str(sdk() / "ndk" / "*")))[-1])


def tool(name: str) -> str:
    found = shutil.which(name)
    if found:
        return found
    for c in sorted(glob.glob(str(sdk() / "cmake" / "*" / "bin" / (name + (".exe" if os.name == "nt" else ""))))):
        found = c
    if not found:
        sys.exit(f"{name} not found")
    return found


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--target", default="pc", choices=sorted(sbr_build.TARGETS))
    ap.add_argument("--no-bundle", action="store_true")
    a = ap.parse_args(argv)
    build = ROOT / "build" / a.target
    env = dict(os.environ)
    cmake, ninja = tool("cmake"), tool("ninja")
    args = [cmake, "-S", str(ROOT), "-B", str(build), "-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={ninja}",
            "-DCMAKE_BUILD_TYPE=Release"]
    if a.target == "pc":
        env.update(sbr_build.msvc_env(ROOT / "build" / "cache"))
        clang = sbr_build.compiler("pc")
        args += [f"-DCMAKE_CXX_COMPILER={clang}", "-DCMAKE_CXX_COMPILER_TARGET=x86_64-pc-windows-msvc",
                 "-DCMAKE_LINKER_TYPE=MSVC", "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL"]
    elif a.target.startswith("android"):
        abi = "arm64-v8a" if a.target == "android-arm64" else "x86_64"
        # EmuGaMind's floor (minSdk 36): the game and its harness use the thermal API. Tactic bundles keep their own.
        args += [f"-DCMAKE_TOOLCHAIN_FILE={ndk() / 'build/cmake/android.toolchain.cmake'}", f"-DANDROID_ABI={abi}",
                 "-DANDROID_PLATFORM=android-36", "-DANDROID_STL=c++_static"]
    else:
        args += ["-DCMAKE_CXX_COMPILER=clang++"]
    subprocess.run(args, check=True, env=env)
    subprocess.run([cmake, "--build", str(build)], check=True, env=env)
    if not a.no_bundle:
        out = ROOT / "build" / "bundles" / ("" if a.target in ("pc", "linux-x86_64") else a.target) / ("reference" + sbr_build.TARGETS[a.target]["ext"])
        return sbr_build.build([ROOT / "reference"], a.target, out, ROOT / "build" / "cache", os.cpu_count() or 4)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
