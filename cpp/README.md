# Snake Battle Royale (C++)

The C++ engine of Snake Battle Royale: the same game as the Kotlin arena (`arena/engine`), cell for cell and random
number for random number, with tactics written in a safe subset of C++ and loaded from one shared library (a
"bundle"). It builds for Windows (PC), Linux and Android (arm64, x86_64). The engine has no platform code; the
Android app (ISSAGAMDROID) links `sbr_engine` and `sbr_loader` and draws the game itself.

```
include/snake_api.h     the tactic API (what a tactic sees), no includes
include/sbr_bundle.h    the bundle's C entry table
engine/                 the game: Arena, Rules, Body, PyRandom, FoodRace, features, Brain (DQN), telemetry...
runtime/                linked into every bundle: fuel, memory and fault handling around each call
loader/                 opens a bundle (LoadLibrary / dlopen) and checks its ABI
runner/                 sbr: the PC runner (check, run, bench)
reference/              the organizer's reference tactics, ported from arena/reference
tools/checker/          sbr_check.py: the safe-subset checker
tools/sbr_build.py      builds a bundle from tactic files
tools/build.py          builds the engine, the runner and the reference bundle for one target
tools/parity.py         compares game digests across builds, machines and (organizer only) the Kotlin arena
tools/tactic_parity.py  plays each tactic (or all together) here and in the Kotlin arena and compares the digests
tests/                  the checker test and its bad tactics
```

The competing tactics live outside this folder, in `../tactics/cpp/` (the 19 published Kotlin tactics, translated
move for move), with `rules_cpp.txt`, the rules given to the models (`../tools/rules_chat_cpp.txt`: the short chat
version). Run every command below from `cpp/`.

## Build

Needs Python 3, CMake and Ninja (the Android SDK's `cmake/*/bin` is used when they are not on PATH), and the Android
NDK's clang (found under `%LOCALAPPDATA%\Android\Sdk\ndk`, or set `SBR_CLANG`). On Windows the PC target uses that
clang with MSVC's headers and libraries (vcvars64 of Visual Studio, or set `SBR_VCVARS`) and `-fuse-ld=link`.

```
py -3.15 tools/build.py                          # PC: build/pc/sbr.exe + build/bundles/reference.dll
py -3.15 tools/build.py --target android-arm64   # build/android-arm64/{libsbr_engine.a,libsbr_loader.a,sbr} + bundle
python3 tools/build.py --target linux-x86_64     # system clang
```

Everything is compiled with `-ffp-contract=off -fno-fast-math`, so float results are the same on every target.

A bundle of tactics:

```
py -3.15 tools/sbr_build.py --target pc --out build/bundles/tactics.dll ../tactics/cpp
py -3.15 tools/sbr_build.py --target android-arm64 --out build/bundles/tactics-arm64.so ../tactics/cpp
```

Each file is checked, instrumented, wrapped in a namespace of its own and compiled; checks and objects are cached by
sha256 (`build/cache`), so after the first build only changed tactics are checked and compiled again. A manifest
`<out>.json` lists name, sha256 and size of each tactic.

## Commands

```
sbr check [files...]     checker + compiler, then 216 random positions and a 400-snake crowd per tactic
sbr run   [--hours H | --ticks N] [--snakes N] [--threads T] [--refs] [--out DIR] ...
                         unattended tournament: the bundle's tactics plus learning DQN snakes;
                         writes DIR/telemetry.json and DIR/q_tables.bin
sbr bench [--snakes 400] [--cells 390x180] [--threads T] [--seed S] [--digest N] [--dqn N]
          [--no-files] [--no-time-limit] [--ref NAME]
                         a real game at full speed, timed; --digest N prints a CRC of the game every N turns
```

`sbr` with no command lists every option. Run it from the repository root (bundles default to `build/bundles/`).

Tests and parity:

```
py -3.15 tests/test_checker.py       # bad tactics rejected or contained, reference tactics accepted
py -3.15 tools/parity.py --adb --dqn # same digests on 1 and all threads, and on a phone over adb
py -3.15 tools/tactic_parity.py --kotlin <launcher> --budget-us 10000000 [--all]
                                     # organizer only: each tactic against its Kotlin original
```

## The safe subset

A tactic is one `.cpp` file that includes `"snake_api.h"` and defines exactly one class derived from
`sapi::SnakeTactic`:

```cpp
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        for (int m : p.validMoves) {
            // ...
        }
        return p.validMoves[0];
    }
};
```

The API (`include/snake_api.h`) has the names of the Kotlin arena's `Api.kt`: `Perception` (board size, turn, own
body, foods, enemies, the `bodies` count per cell, collision rules, `validMoves`, scratch arrays `marks`/`queue`
with `newMark()`, `foodRivalDistance`, `fuelLeft()`, `nanosLeft()`), `Move`, `Enemy`, `View<T>` (read-only,
bounds-checked, `contains`/`indexOf`), `Vec<T>` (a growable, bounds-checked array, the only memory a tactic owns),
`abs/min/max/clamp/sqrt/floor/ceil/floorMod` and `INT_MAX_VALUE/INT_MIN_VALUE/LONG_MAX_VALUE/LONG_MIN_VALUE`.

`nanosLeft()` is Kotlin's, on a clock made of fuel: the call's time budget less the fuel used so far at the rate the
budget gives (the whole fuel stands for the whole budget: 4 ns per unit with today's rules; with unlimited fuel,
`bench --no-time-limit`, the fuel the budget would get). So a tactic that scales its search to the time left plays
the same moves on every machine. In the Kotlin arena the same call reads the wall clock, so a Kotlin tactic that
uses it is not repeatable there (a GC pause or a JIT compile changes its moves); `tools/tactic_parity.py --budget-us`
gives both sides a budget no call reaches, for an exact comparison.

The checker (`tools/checker/sbr_check.py`) parses the file with clang (`-ast-dump=json`) and refuses:

- preprocessor lines other than the one `#include "snake_api.h"`; line continuations, digraphs, `[[...]]`,
  non-ASCII outside comments, string literals
- pointers, references returned from functions, C arrays, `new`/`delete`, unions, bit-fields, function pointers
- `std`, `sapi::detail`, names starting with `_`, `extern`, `asm`, `goto` and labels, exceptions, `thread_local`,
  `volatile`, `mutable`, atomics, coroutines, `reinterpret_cast`/`const_cast`/`dynamic_cast`, `typeid`, `decltype`
- templates, concepts, `auto` parameters, variadic functions, `constexpr` functions, destructors
- mutable globals and statics (only `constexpr` ones: snakes decide in parallel)
- `long`, plain `char`, `long double`, `wchar_t` (sizes or signs differ between machines)
- engine views (`View`, `Perception`) or references kept in fields
- loops whose body is not in braces (the fuel counter goes there)
- functions declared but not defined in the file, `main`, more or fewer than one `SnakeTactic` class

What passes is instrumented: one unit of fuel at every function entry and every loop iteration; integer `/`, `%`,
`<<`, `>>` go through helpers with Java's results (division by zero is a fault, shifts mask their count); casts
from floating point to integers saturate like Java's. A file's verdict is cached by the sha256 of the file, the
checker and `snake_api.h`.

At run time each `decide()` call gets a fuel budget (`Rules::budgetFuel`: 250,000 units per millisecond of the
Kotlin arena's time budget, 62,500 at 400 snakes), a call depth limit (512) and 1 MiB of memory per instance.
`nanosLeft()` reaches 0 when the budget is spent; as in Kotlin (a call over twice its time budget plays at random),
a call is cut off only at twice the budget (`Rules::CUTOFF_FACTOR`) and then loses its turn (a timeout: a random
valid move, counted in the telemetry). So a tactic that stops at `nanosLeft() <= 0` keeps its best move. An index out of range, division by zero, too deep recursion or too much memory stop the call the
same way and count as errors. Storage a `Vec` gives up while growing is freed only after the call, so a stale
reference never reads freed memory. Fuel, not wall time, decides cut-offs, so a game depends only on its seed,
its tactics and the fuel per call.

## Bundles

A bundle exports one C function, `sbr_bundle()`, returning `SbrBundle` (`include/sbr_bundle.h`): the ABI and API
versions and a table of `SbrTactic` entries (name, sha256, code size, `create`, `destroy`, `decide`, `memory`).
Every entry takes an `SbrCall` (fuel, memory limit, depth limit; the fault comes back in it). No C++ type crosses
the boundary except the `Perception` the engine fills, laid out by `snake_api.h` on both sides.
`.github/workflows/bundle.yml` checks the tactics and publishes `tactics-android-arm64.so`,
`tactics-android-x86_64.so` and `manifest.json` to the release `tactics-latest`.
