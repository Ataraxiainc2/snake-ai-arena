# Hand-off: Snake Battle Royale (C++ engine, ROM for EmuGaMind's ISSAGAMDROID)

The repository (github.com/Ataraxiainc2/snake-ai-arena, on this PC `D:\SC\PYGAMES`) holds one arena since 2026-12-11:
this C++ engine and the tactics in `../tactics/cpp/` (`rules_cpp.txt` for agents, `rules_chat_cpp.txt` for chats).
The Python (`SNAKES.py`) and Kotlin arenas were removed then; their history is in git. Run the tools from `cpp/`.

## Building and checking (this PC)

- Set `TMP` and `TEMP` to a folder of your own (`build/test/tmp`) before `sbr check`, `tests/test_checker.py` or
  `make_rom.py`; with the Windows Temp the link step fails (LNK1104) and the checker tests report MISSING.
- `py -3.15 tools/build.py` (PC), `--target android-arm64` (phone). NDK clang 21 with MSVC 14.52 needs
  `-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH` (harmless).
- `build/pc/sbr.exe check FILES`: checker, compile, 216 positions, a 400-snake crowd. Run checks one at a time: they
  share `build/check`.
- A PC game like the phone's: `sbr run --ticks 30000 --snakes 388 --cells 390x180 --foods 155 --fps 0 --seed S
  --rivals-kill-at never --comeback always --bundle X.dll --out DIR` (bundle: `tools/sbr_build.py --target pc`).
  `--rivals-kill-at 300` is the PC rule; on a crowded board it stops every tactic near 300, so it says little.
- `tools/parity.py --adb --dqn`: the digests of `tests/digests_seed7.txt` on 1 and all threads and on the phone.

## The ROM

`py -3.15 tools/make_rom.py` builds `build/rom/snake_battle_royale.gdr` (game.so, the offline tactics bundle, its
manifest, game.cfg) and the published `.7z`. Only what changed is redone: a tactic not checked as it is now goes
through `sbr check` (remembered by sha256 in `build/cache/battery.json`; a FAIL stops the build), the bundle is
relinked only when an object changed, and an unchanged .gdr is not rewritten (the .7z stores no file times).

- Test copy on the phone: force-stop `com.issasoda.emugamind`, write the .gdr to
  `files/roms/issaarcade_snake/snake_battle_royale.gdr` with `run-as`, and put the Firestore doc
  `games/issaarcade_snake` with the new md5 (.7z), crc32 (.gdr) and `updated_at` in `files/games_dev/
  issaarcade_snake.json`, so the app keeps it. Never overwrite the .gdr while the game runs.
- Publish (DAN's yes, after his phone test): `ia upload ISSAR0W5 ... --remote-name=android/snake_battle_royale.7z`,
  check archive.org's md5, update the Firestore doc, delete the phone's `games_dev` override.
- GitHub: a push to `main` that touches `tactics/cpp` or the engine runs `.github/workflows/bundle.yml`, which checks
  every tactic and publishes the release `tactics-latest`; phones take it at launch when it is newer and its sha256
  matches. Pushes need DAN's yes.

## The game (`game/`)

| File | What |
|---|---|
| `snake_game.cpp` | Screens (setup, name keyboard, match, menu, final report), 60 fps. Pad only, no touch |
| `match.*` | A match on its own thread: seats, tactics, budget, the ticks the frames grant |
| `budget.*` | The per-device fuel per call (below) |
| `updates.*` | Tactic updates: `tactics-latest` manifest, sha256 check, else the ROM's copy (newest wins) |
| `records.*` | settings.json, players.json, games.json (last 30, with the budget) |
| `watch.*`, `commentary.*` | The lines and voice at the top of the board; the player's AI comment (ABI 3) |
| `canvas.*`, `looks.*`, `text.*`, `json.*`, `sha256.*` | Drawing, colours, three languages, JSON, sha256 |

- Setup: snakes, food, speed, the scores from which the own body, the walls and the rivals kill, the warning before
  each rule (600 turns: the score reached, then the rule) and the turns of starvation; each automatic, a few presets
  or "exact: N" (A types it). Automatic: the own body from 100, the walls from 200 (on the phone's 388 snakes they
  ranked the tactics the most alike from seed to seed: 0.62 against 0.42 for 200/390 and 0.53 for 50/100), the
  rivals never by default. After dying: plays on, out until the next
  round, automatic. The setup list scrolls (12 rows on screen). Save states are version 2 (the walls' and rivals'
  clocks); version 1 still loads, on 100 and 200. With fewer seats than tactics, seats go
  by the best score in `q_tables.bin` (a tactic's adjusted for code length); learners keep 3 seats (at most half);
  without history the choice is random by the match seed.
- In the match: Start opens the menu, RT shows or hides the live standings (remembered), Y and X spotlight and follow
  your snake. Food is drawn above every body.
- Budget: a hidden arena measures the device's fuel per ms; per call = fuel/ms x turn ms x 0.6 x heat x battery /
  tactic snakes, within [rule/4, rule x 32], refreshed each episode and every 30 s. `locked_budget` plays the rules'.
- Save states (ABI 4): setup and match (arena, DQN, clocks); not the replay buffer or the tactics' own memory.
- Learners (`engine/brain.*`, since 2026-12-11): one Double DQN, 72 inputs (the 23 values plus a 7x7 view around
  the head) -> 64 -> 64 -> 4, gamma 0.97, 64 samples a turn from a 100,000-step buffer (int16), trained in 8 fixed
  parts on the worker threads. The shield's room search follows the tail (own cells open as it moves on) up to 2,500
  cells. A death costs the learners 0.1 per point more, up to 85 (tactics still see -15). The next move's value counts
  only moves the snake can take (bootstrapping from never-taken moves ran away once with gamma 0.97: loss 1,430), and
  targets are clamped to the range the rewards allow. `q_tables.bin` is SNK3
  (inputs after the magic); an SNK2 file or save state (23 inputs) loads with the view's weights at zero.
- Telemetry (`files/saves/issaarcade_snake/telemetry.json`): ranking, per tactic max, deaths by cause and score phase,
  fuel, timeouts, errors, over_budget; `integrity` lists problems.

## Tactics

- Names: `Lab-Model[_Effort].cpp`; NAI's files end `_NAI` (only NAI edits them), IAN's `_IAN`.
- Models answer prompts DAN runs; validate their file (`sbr check`), fix small slips keeping the model's idea (a lost
  `<`, a stray "Code" line from a chat, braces, a missing `};`), and re-prompt when the idea is wrong.
- Before a tactic goes in: 3 seeds of the phone-like PC game against the unchanged file, no errors, no timeouts.
- No comments in tactic files: they count in the length and broke pasted files.
- What kills comes from `p.selfCollision`, `p.selfCollisionWarning`, `p.wallCollision`, `p.enemyCollision`, never
  from the score; guessing from the score was the most common bug (deaths at 299-302).

## Things noticed, not done

- The snakes' heads are not interpolated between turns in the zoomed view.
- No tactic random generator; an entry that wants one needs a `sapi` generator seeded per snake by the engine.
- With many threads a call's wall time is 1.5-2x its single-thread time (cache sharing); fuel does not see it.
