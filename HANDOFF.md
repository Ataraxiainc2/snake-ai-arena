# Hand-off: phase 1 done, phase 2 next

## State (phase 1)

Source of truth: the Kotlin arena in `D:\SC\PYGAMES\kotlin` (read only), `arena/api`, `arena/engine`,
`arena/reference`, `Bench.kt`, `Check.kt`, `Runner.kt`.

| Piece | Where | Status |
|---|---|---|
| Tactic API | `include/snake_api.h` | Api.kt's names; bounds-checked `View`/`Vec`/`Scratch`; freestanding |
| Engine | `engine/` | Arena, Body, Rules, FoodRace, features, PointGrid, PyRandom (MT19937, exact), KotlinRandom, Snake, Standings, Names, Palette, Telemetry, Brain (DQN, Java weight file format) |
| Bundle runtime + loader | `runtime/`, `loader/`, `include/sbr_bundle.h` | C entry table; fuel, depth, memory, faults |
| Checker | `tools/checker/sbr_check.py` | clang AST, safe subset, fuel instrumentation, Java arithmetic, sha256 cache |
| Bundle builder | `tools/sbr_build.py` | pc, linux-x86_64, android-arm64, android-x86_64; per-tactic object cache |
| Runner | `runner/` (`sbr check / run / bench`) | ports of Check.kt, Runner.kt, Bench.kt |
| Reference tactics | `reference/` | C++ ports of Kimi, Opus IAN, Opus NAI, Skeleton; all pass the checker |
| Workflow | `.github/workflows/bundle.yml` | written, never run, not pushed |

### Builds

- PC (Windows x64, NDK clang 21 targeting MSVC 14.52, `-fuse-ld=link`): `py -3.15 tools/build.py`. Builds.
- Android arm64 (NDK r30, android-29, c++_static, 16 KB pages): `py -3.15 tools/build.py --target android-arm64`.
  Builds `libsbr_engine.a`, `libsbr_loader.a`, the `sbr` runner and `reference.so`, and they run on the phone
  (SM-S938B over adb, files put in `/data/local/tmp/sbr_phase1` and removed after).
- linux-x86_64 is written but not built (no clang in this PC's WSL), so the workflow's Linux steps are unproven.

### Parity

`tests/digests_seed7.txt` holds the C++ digest lines of `bench --no-files --no-time-limit --seed 7 --digest 100`
on five boards (400 snakes 390x180, 50 snakes 195x90, 20 snakes 40x30, 120 snakes 120x60, and 100 snakes 120x80
with 40 DQN snakes). `tools/parity.py --adb --dqn` shows them identical on the PC with 1 and 24 threads and on
the phone (arm64, 8 threads), the DQN board included. So the C++ engine depends only on seed and tactics, not on
the machine or the thread count.

**Not proven: the same digests as the Kotlin arena.** On this PC the Kotlin arena is locked to the organizer's key
(`~/.snake-arena/organizer.sha256`; `bench` is one of the locked commands, and agents are to be refused). I did not
run it. No Kotlin digest was recorded anywhere either. To finish the proof the organizer runs, from
`D:\SC\PYGAMES`:

```
<kotlin launcher> bench --no-files --no-time-limit --seed 7 --digest 100
<kotlin launcher> bench --no-files --no-time-limit --seed 7 --digest 100 --snakes 50 --cells 195x90
<kotlin launcher> bench --no-files --no-time-limit --seed 7 --digest 100 --snakes 20 --cells 40x30 --warmup 1500 --ticks 1500
<kotlin launcher> bench --no-files --no-time-limit --seed 7 --digest 100 --snakes 120 --cells 120x60 --warmup 3000
```

and compares with `tests/digests_seed7.txt` (or runs `py -3.15 tools/parity.py --kotlin <launcher>`), where the
launcher is `%USERPROFILE%\.snake-arena\build\install\snake-arena-kotlin\bin\snake-arena-kotlin.bat`. If a board
differs, the first differing turn narrows it down: run both with `--digest 1` around that turn.

DQN: the C++ Brain computes `exp` and `pow` in double-double (`engine/det_math.h`), so it gives the same bits on
every C++ target. The JVM's `Math.exp`/`Math.pow` may differ from the correctly rounded result by one ulp, so the
DQN board may drift from Kotlin even where the tactic boards match. Treat DQN parity with Kotlin as unproven. If it
drifts, parity without DQN still holds through the four tactic-only boards.

### Checker test

`py -3.15 tests/test_checker.py` passes:

- `tests/bad_tactics/rejected/`: 32 files, each breaking one rule (pointer, `new`, C array, mutable global,
  static local, extra include, macro, asm, goto, string literal, reinterpret/const cast, thread_local, loop
  without braces, template, `std`, `sapi::detail`, reserved names, builtins, exceptions, union, destructor,
  variadic, undeclared function, long double, volatile, mutable, digraph, non-ASCII, a view kept in a field, a
  function returning a reference, two tactic classes). All are refused for the reason in their `// expect:` line.
- `tests/bad_tactics/contained/`: 7 files that pass the checker and must be stopped while running: an endless
  loop (out of fuel), an index out of range in `bodies` and in a `Vec` (bounds), endless recursion (depth),
  100 M ints (memory), division by zero, and a reference kept across a `Vec` growth (runs harmlessly).
- The 4 reference ports are accepted. In a real game (40 snakes) the endless loop is cut off every turn and
  plays a random move, the out-of-bounds tactic errors every turn, and the game goes on.

### Bench (reference tactics, 390x180, seed 7, 2000 warm-up + 500 timed turns, default fuel)

PC: 24 logical CPUs, Windows 11, with Android Studio busy during the runs, so the timings are noisy (the
400-snake single-thread time measured 2.9 to 6.1 ms per turn across runs).

| snakes | 1 thread | 24 threads |
|---|---|---|
| 50 | 0.29 ms/turn (3460 turns/s) | 0.32 ms (3113/s) |
| 200 | 1.76 ms (568/s) | 0.23 ms (4414/s) |
| 400 | 2.9-6.1 ms (165-347/s) | 2.2-2.6 ms (389-458/s) |

Phone (SM-S938B, arm64):

| snakes | 1 thread | 8 threads |
|---|---|---|
| 50 | 0.14 ms (7024/s) | 0.15 ms (6651/s) |
| 200 | 1.07 ms (938/s) | 0.47 ms (2138/s) |
| 400 | 3.09 ms (324/s) | 0.98 ms (1025/s) |

The engine alone (400 Skeleton snakes, almost free tactics) costs 0.35-0.5 ms per turn on the PC and 0.25 ms on
the phone. On the PC, 400 snakes stop scaling past about 4 threads. Each reference tactic keeps its own
board-sized `Vec` (280 KB at 390x180) and writes to it at random, so 400 of them overflow the caches. That is a
guess, not measured. The phone scales well at 8 threads.

### Choices to review

- Fuel: `Rules::FUEL_PER_MS = 250,000` units per millisecond of the Kotlin time budget (one unit is about 4 ns of a
  busy loop on this PC, and about the same on the phone). At 400 snakes a call gets 62,500 units. The reference
  tactics use up to 5,500.
- Memory per tactic instance: 1 MiB. Call depth: 512.
- Tactics decide in parallel. Their moves are applied afterwards in list order, so the thread count does not
  change the game.
- A fault other than fuel counts as an error (`exceptions`) and plays a random valid move, like an exception in
  Kotlin. Running out of fuel counts as a timeout.

## Phase 2

1. **Translate the 19 tactics** from `PYGAMES/kotlin/tactics/*.kt` into `tactics/*.cpp`, one file each, same
   file names. Keep behaviour identical: follow the reference ports (`reference/`) for how Kotlin maps to the
   subset (`IntArray` fields become `Vec<int>`, `HashSet`s of cells become `p.marks` + `p.newMark()`, BFS queues
   use `p.queue`, `Random` would need a `sapi` generator: none is exposed yet). Check each file with
   `build/pc/sbr.exe check tactics/X.cpp`. For parity, compare a bench with `--fill-loaded` against Kotlin's.
2. **rules_cpp.txt**: the rules given to the models, the C++ counterpart of `kotlin/tactics/rules_kotlin.txt`.
   Use the subset list in README.md and the API of `snake_api.h`, with one complete example tactic.
3. **The ROM and the ISSAGAMDROID core**: link `libsbr_engine.a` and `libsbr_loader.a` (android-arm64, c++_static)
   into the app's native core. Download the bundle and `manifest.json` from the release (`bundle.yml`), check the
   sha256, `dlopen` it, and drive `Arena::tick()` from the game loop. `Arena` has `humans` slots and
   `humanDirs_` for players, and `fullState` for the drawing. Telemetry is `Telemetry::write`.
4. Push this repository and run the workflow once, after DAN's yes. Then the Linux build and the workflow get
   their first real test.

## Things noticed, not done

- `sbr bench` resets timeouts but not error counts after the warm-up, so its "errors" include warm-up turns.
- Clang from NDK r30 is newer than MSVC 14.52 expects, so the PC build needs
  `-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH`. It is harmless, but a newer Visual Studio would remove it.
- The system has no tactic random generator. If a translated tactic uses `Random`, `snake_api.h` needs one (seeded
  per snake by the engine, so games stay reproducible).
