# Hand-off: phase 3 done (the ROM on ISSAGAMDROID); DAN's three 400-snake rounds and round 4 in

## Where it lives (2026-12-05)

This folder is `cpp/` of snake-ai-arena (github.com/Ataraxiainc2/snake-ai-arena, on this PC `D:\SC\PYGAMES`), with its
history; it was `D:\SC\ISSAGAMES\Snake_Battle_Royale` until then. Every entry of the three arenas lives under
`../tactics/`: `py/`, `kt/` and `cpp/` (the 19 C++ tactics and `rules_cpp.txt`); the short chat rules are
`../tools/rules_chat_cpp.txt`. Run the tools from `cpp/`. `.github/workflows/bundle.yml` (repository root) publishes the
release `tactics-latest`, the manifest URL `tools/make_rom.py` writes into the ROM. Paths below written before the
move (`tactics/X.cpp`) mean `../tactics/cpp/X.cpp` now.

`sbr check` failed on this PC with LNK1104 on a `lnk{...}.tmp` in Temp: sbr_build put the cached Visual Studio
TMP/TEMP over the caller's. Fixed 2026-12-10 (a133421); set TMP/TEMP to a folder of your own (build/test/tmp).

`tools/make_rom.py` works only on what changed: a tactic file not checked as it is now goes through `sbr check`
first (remembered by sha256 in build/cache/battery.json; a FAIL stops the build), the bundle is linked again only
when an object changed, each bundle keeps the manifest it first got (build/rom/manifests-<target>.json), and an
unchanged .gdr is not written again (the .7z stores no file times).

## State (phase 3, 2026-12-05)

The game is a ROM for EmuGaMind's console ISSAGAMDROID (`cores/159_ISSAGAMDROID`, ABI in `game/gamdroid.h`, a copy of
the core's `src/gamdroid.h`, ABI 4 since 2026-12-07: games may make sound, Snake has none yet, and write save states). `py -3.15 tools/make_rom.py`
builds `build/rom/snake_battle_royale.gdr` and the published `.7z` (the .gdr alone, LZMA2 at its strongest, ~0.4 MB):
`game.so`
(engine + loader + screens, stripped, only `gamdroid_game` exported), the offline tactics bundle
`tactics/tactics-android-arm64.so`, its `tactics/manifest.json` (sha256, `built` UTC) and `game.cfg` (bundle name,
manifest URL). `--target pc` stages the same files in `build/rom/pc/` for `tests/game_harness.cpp`
(`build/pc/game_harness.exe <rom dir> <work dir> [snakes] [humans] [seconds]`, writes PPM screens; give it a work dir under
`build/`, such as `build/test/state`: in the Windows Temp folder it stops before creating its folders).

Save states (EmuGaMind's save and load in the pause menu, 2026-12-07): `snake_game.cpp` writes the setup and, while a
match is played, `Match::writeState` (seed, clocks, episodes, each snake's tactic name, `Arena::writeState`,
`Brain::writeState`; bytes through `engine/state_io.h`). Kept: bodies, food, scores, lives, milestones, the random
stream, both networks and Adam's moments. Not kept: the replay buffer (refills in seconds) and each tactic's own
memory (a restored tactic starts fresh). In the wait between episodes (inside a turn) the state is the copy the game
thread keeps every 30 turns; while a match prepares it is the setup's. Loading replaces the match on screen without
recording it; the restored match counts down and goes on. `HARNESS_STATE=1` makes the harness save a third into the
match, load two thirds in (`state_saved/loaded/after.ppm`), refuse a damaged state and load into a game just opened
(`state_fresh.ppm`).

| File | What |
|---|---|
| `game/snake_game.cpp` | The module: screens (setup, name keyboard, match, menu, final report) at 1560x720, 30 fps; pads, touch |
| `game/match.*` | A match on its own thread: load tactics, calibrate, play the ticks the frames grant (holds counted in frames) |
| `game/budget.*` | The per-device budget (below) |
| `game/updates.*` | Tactic updates: manifest at launch, sha256 check, read-only download in the cache, else the ROM's copy |
| `game/records.*` | settings.json, players.json (Kotlin format), games.json (last 30, with the budget) |
| `game/watch.*` | Announcements and the timed reports of the Kotlin game (leader, top 5, facts, hints) |
| `game/canvas.*`, `text.*`, `json.*`, `sha256.*` | Drawing, the font (`tools/make_font.py`), the three languages, JSON, sha256 |

The budget: a hidden arena with the match's tactics, board and threads runs at unlimited fuel (15 warm-up ticks, then
>= 400 ms); fuel per ms = fuel used / wall time of the calls. Per call = fuel/ms x turn ms x 0.6 x heat x battery /
tactic snakes, clamped to [rule/4, rule x 32]; heat: thermal status 2/3/>=4 -> 0.6/0.35/0.2, headroom > 0.9 -> x0.7;
battery (not charging) < 30% -> 0.75, < 15% -> 0.5. Refreshed every new episode and every 30 s of play
(`Arena::setFuel`). settings.json `locked_budget` (and `locked_fuel`) plays the rules' fuel or a fixed one: a
tournament. Each game in games.json keeps its budget and per-episode changes; telemetry keeps `fuel_per_call`.
fuel/ms is every thread together, so a call's time is per call / (fuel/ms / min(threads, tactics)): `callNanos`, the
tactics' `nanosLeft()` clock and telemetry's `budget_ms` (over_budget counts calls above it). A tournament keeps the
rules' clock (100 ms / snakes).

PC harness, 200 snakes, 15 s: 15.1 turns/s, 3.0 ms a turn, 3,262,027 fuel per call (this PC 1.55 M/ms on 8 threads,
rules 125,000).

S25 Ultra over adb (`build/android-arm64/game_harness`, watch mode, 15 turns/s asked, 180 s each, charging, room ~29 C):

| Snakes | Board | Fuel per call (rules) | Device fuel/ms, 8 threads | Turns/s | Turn ms avg / max | AP / skin C, thermal status |
|---|---|---|---|---|---|---|
| 50 | 195x90 | 1,417,233 (500,000) | 673,186 | 14.9 | 6.9 / 10.3 | 29.5-30.5 / 29.6-29.9, 0 |
| 200 | 390x180 | 1,435,283 (125,000) | 681,760 | 14.9 | 13.2 / 31.8 | 29.2-29.5 / 29.4-29.6, 0 |
| 400 (388 placed) | 390x180 | 1,342,435 (64,432) | 637,657 | 14.9 | 17.6 / 47.0 | 28.9-29.8 / 29.3-29.7, 0 |

The budget is 3-21x the rules' and the turn stays well inside the 66 ms frame (the tactics stop well before their
fuel); the phone did not warm in 3 minutes, so the heat cap never acted and the budget never changed mid-game. The
shell cannot read the battery files either (battery -1 in the harness); in EmuGaMind the player passes the battery
(GET_DEVICE_POWER). Still to see: a long game (20+ minutes) on the phone in EmuGaMind, to watch the heat cap work.

Open: no AI tactics analysis (the Kotlin game had it); the game checks the release `tactics-latest` of this repository at launch (live since
2026-12-06); the game saves its files at unload and when a match ends.

### After DAN's first test at 400 snakes (2026-12-05)

DAN played 388 placed snakes (19 tactics, 368 DQN, him). Four fixes:

- **Colours** (replaced in the second round, below): patterns for the DQN snakes.
- **Your snake** (replaced in the second round): a thin white outline, a ring in the player's colour, Y spotlight.
- **Voice.** ABI 2 (`gamdroid.h`): `speak()` and `speaking()`; the core asks EmuGaMind, which reads the line with the
  phone's voice in the app's language. `Watch` keeps a queue (player > game > info > rivals, each fresh for 8/15/90/6
  s, at most 6), one line per second at most; model names are read as words. A rule milestone (100/200/300 points) is
  read the first time a rival reaches it, then only shown. On by default, VOICE row in the setup.
- **Compute.** `Arena::tick` observes the DQN and human snakes on worker threads, explores serially (one RNG stream,
  list order) and runs the network forward passes on worker threads with per-thread scratch. The digests are
  identical with 1 and 8 threads (`tests/digests_seed7.txt`). Training is unchanged (serial).

S25 Ultra, 400 snakes + 1 player, 180 s, over adb, old build then new, EmuGaMind also open on the phone (~60% of a
core):

| Build | Turn ms avg / max | CPU (user+sys / real) | Fuel per call | Device fuel/ms | AP / skin C, status |
|---|---|---|---|---|---|
| Before | 17.1 / 44.9 | 69.5 s / 195 s = 0.36 cores | 1,254,081 | 595,689 | 35.0-36.3 / 32.9-33.2, 0 |
| After | 6.9 / 34.9 | 61.5 s / 195 s = 0.32 cores | 1,484,633 | 705,201 | 33.4-36.1 / 32.4-33.0, 0 |

### After DAN's second test (2026-12-05)

"Para 400 snakes es difícil aún ver", and the patterned snakes made it worse (late in a game the checkered DQN bodies
became noise). Changes:

- **Two tiers of solid colours** (`game/looks.*`, `tests/looks_test.cpp`). The players and the AI models: vivid, one
  each, 20 apart in CIELAB (closest pair 21 dE, lightness >= 50). The DQN snakes: 24 muted tones (saturation 0.3-0.4,
  CIELAB lightness 40 or 46, below every contestant), none within 35 degrees of a player's hue; they may share a tone
  (the ranking names them). The AI models also keep 25 degrees clear of a player's hue (34 with DAN's green). Heads are
  the body colour lightened (55% toward white for contestants, 25% for learners).
- **Bodies as paths.** `Snapshot::links` marks which neighbour is the same snake's next segment; a body cell is drawn
  one pixel smaller (cs/5) and joined to its next segment, so touching snakes read as two; heads and food fill the cell.
- **Your snake** (round 2, replaced in round 3). Always: a 2 px white outline (black-edged) round the whole body in its own colours (even where
  another snake crosses it) and a white/black ring breathing round the head (r 26-40 px). Y: a 1.2 s burst (the rest
  dimmed to 30%, a big ring closing on the head). X: a follow camera, cells twice the size, centred on the head and
  wrapping round the board as the board does; X again shows the whole board.
- **HUD.** The hint at 24 px white, the score at 34 px, the turn line at 18 px light grey, all on darker panels.
- **Budget clock** (above): `budget_ms` was the rules' 0.258 ms while a call's fuel meant ~17 ms of one thread; now
  both are the device's per-call time. The 5-10x gap CORES saw was the 8 threads: 646k fuel/ms is all threads, ~80k
  per thread, which matches the measured 0.07-0.17 ms average calls (no hidden overhead outside the call). MAI Code
  sizes its search by nanosLeft() (48 cells under 0.3 ms): it now searches wider on phones.

### After DAN's third test (2026-12-05): ISSAGAMDROID tested once these are in

"Está bien que el color resalte para mi serpiente... ya no necesita el círculo... No la hagas más ancha que las demás".

- **Your snake** (replaces the outline and ring above): exactly the other snakes' path (same width, same 1 px inset),
  drawn again on top in its own vivid colour so a crossing snake never hides it, with its light head. Y's burst and
  X's follow camera stay.
- **Singular counts.** `counted(n, NOUN)` (`game/text.*`) writes a count with its noun, singular for exactly one, in
  es/en/pt: points, foods, snakes, turns, episodes, games, threads, tactics, moves; "1 punto de comida disponible".
- Telemetry of the test (CORES): 4,470 turns, 0 timeouts/errors/invalid/over_budget, budget_ms 16.8, tactics' max fuel
  25k of 1.25M; MAI Code's best went from 235 to 274 with the wider search. The first test ran ~28 min (24,921 turns)
  at 34.6 C skin max, thermal 0: the heat cap never had to act on the S25.


### Round 4 (2026-12-05): the player's AI comments, a voice for the ear, a gliding camera

- **AI comment** (`game/commentary.*`). gamdroid ABI 3 adds `ai_ready`, `ai_ask`, `ai_answer` (EmuGaMind's player
  answers them with the model and key the user set up in the profile: `CoreAiEffect.kt`, environment requests
  `0x20003`-`0x20005`). Without a model the game shows and says nothing about AI (no setup row, no menu line). With
  one: a comment at each episode's end (setup row "Comentario de tu IA", on by default) or on demand with X in the
  game menu; one request at a time, never per turn. The prompt (English, ~1 KB) carries the top five and the players
  further down with their points, best and deaths by cause, and asks for at most 60 words of plain text in the game's
  language. The answer shows for 40 s (B closes it) and the voice reads it before anything else.
- **Voice for the ear.** Every spoken line is built twice (`Watch::say(lambda)`): for the screen, then inside
  `ForVoice` (`game/text.h`), where numbers above 9,999 are rounded in words ("más de 12 mil", "más de un millón de
  jugadas"), model versions are spelled ("Claude Opus cinco punto cinco", "Qwen tres punto ocho"; "375B" dropped),
  dates are "hoy", "ayer" or "14 de marzo de 2025", percentages "5 por ciento", brackets become commas and
  underscores spaces. The top five is read as names only. `tests/voice_test.cpp` renders every line (events, reports,
  all facts) in es/en/pt with huge numbers and fails on 5+ digits in a row, ISO dates, `_`, `·`, `|` or `%`; it also
  checks the AI comment without a model and with a made-up answer.
- **60 fps, gliding X camera.** The game asks for 60 frames a second (the play clock carries the milliseconds'
  remainder; pad repeats are in seconds). The follow camera is a critically damped spring (omega 10, about 3 cells
  behind at 15 turns/s) in fractional cells, drawn with a pixel shift and one extra column and row, taking the wrap
  the short way; a respawn or X jumps at once. On the S25 the board moves 1-2 px a frame instead of a cell per turn.
- S25, 400 + 1 player, 150 s: frame 1.18 ms average (2.71 ms 99th percentile) on the whole board, 1.25 ms (2.54)
  following; turn 7.0 / 23.7 ms average/max; 0.33 of a core; AP 34.5-35.6 C, skin 32.6-32.9 C, status 0. The
  harness takes `HARNESS_AI="text"` for a made-up model and times frames by view.
- Not done: the snakes' heads are not interpolated between turns in the zoomed view (the board glides, the snakes
  still step a cell per turn).

## State (phase 2, 2026-12-05)

### The 19 tactics

`tactics/` holds the 19 published Kotlin tactics (the files git tracks in `PYGAMES/kotlin/tactics`, not the locally
excluded ones), one `.cpp` each with the Kotlin file's name, translated move for move. None uses `Random`. The
mapping, as in `reference/`: fields stay fields; `p.marks`/`p.queue` are passed to helpers as `const Scratch&`
(an engine view may not live in a field); `IntArray` parameters become `const View<int>&`; Kotlin's local functions
(DeepSeek, Gemini 3.8 Flash, Kiro, Grok) become members and the locals they read become fields; `repeat(n)` and
`x in a..b` become loops and comparisons; `minOfOrNull` (IAN) is a loop; Kotlin's `if` expressions become `?:`
with the same grouping. All 19 pass `sbr check` (no fault, no invalid move, nothing cut off) and
`tests/test_checker.py`, which now also accepts every file in `tactics/` and the example of `tactics/rules_cpp.txt`.

API additions (`snake_api.h`, `SAPI_VERSION` 2, so the loader refuses bundles built against version 1):

- `nanosLeft()`: 18 of the 19 read Kotlin's `nanosLeft()` (all but DeepSeek). Here it is a clock made of fuel:
  the call's time budget less the fuel used at the rate the budget gives (the fuel budget stands for the time
  budget, 4 ns per unit today; with unlimited fuel, the fuel the budget would get). It is the same on every machine, so the thresholds the tactics use (MAI: search cap 48 below 0.3 ms, 160 below 1 ms;
  Flash-Lite: stop the flood under 50 us; Qwen: under 80 ns; the rest: stop between candidates at 0) give the same
  moves on a phone and a PC. Computed in double, so a 10 s budget does not overflow.
- `View::indexOf` and `Vec::indexOf` (Argon uses `foods.indexOf`), `INT_MIN_VALUE`, `LONG_MAX_VALUE`,
  `LONG_MIN_VALUE`.

Engine change: **a call is cut off at twice its fuel budget** (`Rules::CUTOFF_FACTOR = 2`), while `nanosLeft()`
reaches 0 at the budget. Before, both happened at the budget, so a tactic never saw `nanosLeft() <= 0`: the call
was killed and played at random. In a 20,000-turn 400-snake game that cut off 3,952 calls of 15 tactics (176 to 371
each, about 0.05%), where Kotlin's tactics stop between candidates and keep their best move. Kotlin itself plays a
call at random only over twice its time budget, so this is the same rule. With it: 0 cut-offs in the same game, on
the PC and on the phone; the heaviest calls stop at 86,000-103,000 fuel (the cut-off is 125,000).
`sbr check` follows Kotlin's Check.kt: FAIL when the median call is cut off, WARNING when the crowd average is
above the budget. Telemetry has `fuel_cutoff` next to `fuel_per_call`.

Smaller changes: `sbr bench` also resets error and invalid counts after the warm-up; `tools/sbr_build.py` orders a
folder's files by name, case-sensitive (the Kotlin loader's order, which decides the snakes' order).

### Parity with Kotlin (`tools/tactic_parity.py`)

Each run plays `bench --fill-loaded --no-time-limit --seed 7 --digest 100` here and in the Kotlin arena (from a
scratch folder holding only that run's `.kt` files) and compares every digest line.

**Exact: identical on every board.** With `--budget-us 10000000` on both sides (no clock threshold is ever reached,
so Kotlin is repeatable):

- each of the 19 alone (every snake plays it): 400 snakes 390x180, 50 snakes 195x90, 20 snakes 40x30 (3,000
  turns), and a long 20-snake game (10,000 turns, 85 digest lines, scores past 300, rivals' bodies killing):
  76 runs, all identical;
- all 19 together: 400, 50, 20 and 120 snakes (120x60), and the long 20-snake game: identical (run again with
  the final build, cut-off included: "all identical").

Several tactics play the very same game as others in some of these runs (e.g. Haiku, ByteDance and Grok on the long
board): their code differs only in branches those games never reach. Gemini Flash-Lite never eats (best 0 in every
run, in Kotlin too): its `bl()` treats a food cell as a wall while the board wraps.

**At the real budgets Kotlin is not repeatable, so it cannot match bit for bit.** Kotlin's `nanosLeft()` reads the
wall clock: a JIT compile or a GC pause pushes a call past a threshold and changes its move. Two Kotlin runs of the
same command (all 19, default budget) differ from each other on every board (first differing turns 1 and 49 at 400
snakes, 17 and 21 at 50, 966 on the 20-snake board in one of the two runs; the other matched C++ exactly there).
The C++ side is the same on every run and machine. Single tactics at the real budget: DeepSeek (no clock), MAI at 50
snakes and Flash-Lite at 400 and 50 match Kotlin exactly in two runs; MAI at 400 snakes differs, and its two Kotlin
runs differ from each other (turns 385 and 1014), so that is the clock too. Up to its first slow call, MAI matches,
which shows the fuel clock gives the same 48-cell cap as Kotlin's 0.25 ms budget.

### Bench: the 19 together (`bench --fill-loaded --seed 7`, 2,000 warm-up + 500 timed turns, default fuel)

Every snake plays one of the 19 (copies in file order). 50 snakes on 195x90, 200 and 400 on 390x180. Same digests
on the PC (1 and 24 threads) and on the phone (1 and 8 threads) at every size. 0 timeouts, 0 errors everywhere.

| snakes | PC 1 thread | PC 24 threads | Phone 1 thread | Phone 8 threads |
|---|---|---|---|---|
| 50 | 0.99 ms/turn (1010/s) | 0.15 ms (6686/s) | 1.05 ms (951/s) | 0.42 ms (2407/s) |
| 200 | 3.68 ms (272/s) | 0.46 ms (2166/s) | 4.24 ms (236/s) | 1.03 ms (975/s) |
| 400 | 8.78 ms (114/s) | 1.02 ms (983/s) | 10.24 ms (98/s) | 2.46 ms (407/s) |

PC: 24 logical CPUs, Windows 11, otherwise quiet. Phone: SM-S938B over adb (files in `/data/local/tmp/sbr_phase2`,
removed after). Long game, 400 snakes, 20,000 timed turns (bodies 199 cells on average, best score 319): PC 24
threads 1.19 ms/turn (842/s), phone 8 threads 3.66 ms/turn (273/s); same fuel figures on both, so the same game.
A call costs more per call with many threads than with one (shared caches; 0.058 vs 0.030 ms for Flash Latest at 400
snakes on the PC), but the turn is far shorter.

Fuel per call, mean / max, in these 2,500-turn games (the same on PC and phone), against the budget (500,000 per
call at 50 snakes, 125,000 at 200, 62,500 at 400; cut off at twice that). The last column is the 20,000-turn
400-snake game, where bodies grow longer:

| tactic | 50 snakes | 200 snakes | 400 snakes | 400, long game |
|---|---|---|---|---|
| Alibaba-Qwen3.8_Flash | 5,269 / 6,776 | 5,391 / 7,077 | 6,451 / 9,392 | 8,593 / 36,727 |
| Anthropic-Claude_Haiku_5.5 | 7,300 / 9,603 | 7,009 / 9,271 | 8,763 / 11,673 | 9,559 / 89,412 |
| Anthropic-Claude_Opus_5.5 | 9,094 / 11,458 | 9,060 / 12,579 | 10,540 / 14,933 | 11,735 / 89,487 |
| Anthropic-Claude_Opus_5.5_High_IAN | 10,667 / 13,001 | 10,639 / 13,491 | 12,248 / 17,213 | 13,362 / 89,976 |
| Anthropic-Claude_Sonnet_5.5 | 7,181 / 9,709 | 7,400 / 9,716 | 8,753 / 12,277 | 9,657 / 89,783 |
| ByteDance-Seed_2.1_Turbo | 7,014 / 9,341 | 7,212 / 9,757 | 8,450 / 11,676 | 9,516 / 88,199 |
| Cognition-SWE-1.6_Slow | 7,414 / 9,308 | 7,110 / 9,832 | 8,888 / 12,444 | 9,216 / 88,683 |
| DeepSeek-DeepSeek_V4_Pro | 5,690 / 9,147 | 6,937 / 9,862 | 8,419 / 12,252 | 9,480 / 91,677 |
| Google-Gemini_3.1_Pro_Preview | 5,961 / 9,617 | 6,169 / 9,368 | 8,123 / 11,960 | 10,341 / 86,425 |
| Google-Gemini_3.8_Flash_Medium | 6,627 / 8,298 | 6,824 / 9,694 | 8,596 / 12,198 | 10,840 / 89,827 |
| Google-Gemini_4_Argon_Medium | 9,271 / 12,154 | 9,004 / 11,576 | 10,904 / 15,637 | 11,991 / 103,226 |
| Google-Gemini_Flash-Lite_Latest | 3,371 / 3,995 | 3,891 / 4,237 | 4,108 / 4,695 | 4,200 / 4,695 |
| Google-Gemini_Flash_Latest | 13,036 / 15,131 | 12,364 / 16,537 | 13,669 / 20,388 | 15,791 / 86,461 |
| Google-Gemini_Pro_Latest | 1,968 / 3,773 | 2,506 / 3,867 | 3,551 / 5,511 | 2,752 / 8,769 |
| IFM-K2_Horizon_375B_A23B | 6,615 / 8,347 | 7,138 / 9,797 | 8,071 / 11,508 | 10,742 / 88,154 |
| Microsoft-MAI-Code-1.1-Flash | 9,654 / 12,499 | 4,803 / 5,978 | 3,105 / 3,958 | 2,896 / 76,966 |
| OpenAI-GPT-5.6_Terra_High | 10,805 / 13,664 | 9,833 / 14,059 | 11,436 / 16,017 | 12,814 / 86,243 |
| Unknown-Kiro | 90 / 140 | 1,051 / 8,726 | 5,761 / 11,635 | 6,926 / 87,211 |
| xAI-Grok_4.6_Medium | 6,897 / 8,740 | 7,139 / 9,430 | 8,575 / 12,352 | 9,292 / 89,172 |

So a typical call uses 1-25% of today's budget; only the rare call with a long body reaches it, and those now stop
there by themselves. MAI shrinks its search as the budget falls (48 cells at 400 snakes). Kiro plays a cheap greedy
move below score 100.

### Rules for the models

`tactics/rules_cpp.txt` (the C++ counterpart of `kotlin/tactics/rules_kotlin.txt`): what an agent may do, the code
shape, the API, the safe subset, limits and what a timeout or error costs, how a file is checked, the game, and one
complete example tactic (checked by `tests/test_checker.py`). `tools/rules_chat_cpp.txt` is the short chat version.
Per DAN (2026-12-05): no advice to improve entries in either file (no "what wins", no per-entry notes); improving the
entries is DAN's own work, done apart.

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

**Same digests as the Kotlin arena: proven** (2026-12-05, DAN allowed running the locked Kotlin arena). `py -3.15 tools/parity.py --dqn --kotlin <launcher> --kotlin-cwd D:/SC/PYGAMES` gave identical digest lines for C++ (1 and 24 threads) and Kotlin on all five boards, the 40-DQN board included: "all columns identical". The launcher is `%USERPROFILE%/.snake-arena/build/install/snake-arena-kotlin/bin/snake-arena-kotlin.bat`.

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
  busy loop on this PC, and about the same on the phone). At 400 snakes a call gets 62,500 units and is cut off at
  twice that (phase 2). The reference tactics use up to 5,500; the 19 tactics 3,000-14,000 on average (table above).
- Memory per tactic instance: 1 MiB. Call depth: 512.
- Tactics decide in parallel. Their moves are applied afterwards in list order, so the thread count does not
  change the game.
- A fault other than fuel counts as an error (`exceptions`) and plays a random valid move, like an exception in
  Kotlin. Running past the cut-off (twice the fuel budget) counts as a timeout.

DAN (2026-12-05): these numbers are a start, to be calibrated as we test. The aim is not a light game but one that
uses the machine fully at its peaks without wasting compute. To build in phase 3:
- The budget follows the machine: at launch (and when the snake count changes) the game measures how much fuel
  per millisecond this device's cores give, and sets the per-call fuel so a turn fills the target frame time across
  all cores. A stronger phone lets tactics think deeper.
- The fuel a game used is saved with it (settings, replay, telemetry), so any game replays identically from its
  seed, tactics and budget. A tournament can still fix one budget for every machine.
- No idle compute: threads follow the cores the device offers; heat and battery cap the target, not a fixed limit.
- Memory and depth limits are raised or lowered from what the tactics actually use in long runs (telemetry).

## Phase 3 (the plan as written before it was built)

1. **The ROM and the ISSAGAMDROID core**: link `libsbr_engine.a` and `libsbr_loader.a` (android-arm64, c++_static)
   into the app's native core. Download the bundle and `manifest.json` from the release (`bundle.yml`), check the
   sha256, `dlopen` it, and drive `Arena::tick()` from the game loop. `Arena` has `humans` slots and
   `humanDirs_` for players, and `fullState` for the drawing. Telemetry is `Telemetry::write`.
2. **The budget follows the machine** (DAN's request, "Choices to review" above). Where it plugs in: `ArenaConfig::fuel`
   is the per-call fuel budget (0 = `Rules::budgetFuel(snakes)`), the cut-off is `Rules::CUTOFF_FACTOR` times it, and
   `nanosLeft()` scales with it (the fuel budget stands for the time budget), so a bigger per-device budget lets the
   time-aware tactics (18 of 19) search deeper with no change to them. To build: measure this device's fuel per ms
   across its cores at launch and when the snake count changes; set `fuel` so a turn fills the target frame time;
   save the budget with the game (settings, replay, telemetry already has `fuel_per_call` and `fuel_cutoff`) so a
   game replays exactly from seed, tactics and budget; heat and battery cap the target. Today's figures to start
   from: the 19 use 1-25% of the fixed budget on average, so a phone has room; the 400-snake turn takes 2.5 ms
   with 8 threads on the S25 (0.4 ms of it the engine alone).
3. Memory (1 MiB) and depth (512) limits: the 19 use no `Vec` (0 KB per snake) and shallow calls; calibrate from
   telemetry when new entries arrive.
4. Push this repository and run the workflow once, after DAN's yes. Then the Linux build and the workflow get
   their first real test.

## Things noticed, not done

- Clang from NDK r30 is newer than MSVC 14.52 expects, so the PC build needs
  `-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH`. It is harmless, but a newer Visual Studio would remove it.
- There is still no tactic random generator; none of the 19 needs one. A future entry that wants one needs a
  `sapi` generator seeded per snake by the engine.
- With many threads, a call's wall time is 1.5-2x its single-thread time (cache sharing), on the PC and the phone.
  Fuel does not see it; the per-device budget of item 2 should be measured with all cores busy.
- `tools/tactic_parity.py` runs the Kotlin side single-threaded and takes about 3 minutes per tactic for the three
  short boards; the 19 alone were run in 5 parallel groups (the strict mode does not depend on timing).
