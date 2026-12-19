# 290: Local multiplayer post-finish countdown timer

Status: current
Checked: 2026-12-19

Branch `main`, started 2026-12-19.

## Goal and acceptance

In retail PS2 local split-screen (`D_004B25A0.x288 >= 2`), `func_0019F9B0` (`src/unsorted/0019F9B0.c`)
waits until **every** human player crosses the finish line (`obj->x44 >= mode`) before calling
`func_001B45F8(D_004B1F40, 1, time * 60)` to transition to the post-race results screen. If one
player falls far behind or stops racing, the other players must wait indefinitely.

Online rooms (`port/hle/online.c`, `race_banner`) already solve this with a post-finish countdown
banner (`<WHO> FINISHED - RACE ENDS IN M:SS`), a large 10-second final countdown (`10`..`1`), and
a `TIME UP` / `TIME UP - DNF` banner when time expires.

Goal: add a configurable **Post-Finish Countdown Timer** for local multiplayer races (`2P`, `3P`,
and `4P` split-screen, offline only):

1. **Chooseable Game Setting (`REVIVED SETTINGS > Game`):**
   - Key `split_finish_timer`, env `DHD_SPLIT_FINISH_TIMER` in `port/render/settings/src/table.rs`,
     `port/hle/pc_settings.c`, `port/host/phone.c`, and generated `port/hle/settings_table.h`.
   - Choices: `Off` (`0`), `10s`, `15s`, `20s`, `25s`, `30s`, `35s`, `40s`, `45s`.
   - `builtin: "0"` so deterministic tool runs (including the 2P `split` state trace) stay
     byte-identical to retail.
   - Player `default`: `"30"` (30s).
   - Live setting (takes effect immediately).
2. **Game-clock countdown mechanics (`port/hle/split_finish.c`):**
   - Active only in offline local multiplayer races (`D_004B25A0.x288 >= 2`, not online, not
     Mosh Pit `x10C == 15`, not replay/attract `x10C == 10`, not Dual Slalom `x10C == 13`,
     race phase `D_0043EEC0.x488` in `2..4`, and setting `> 0`).
   - Starts automatically once the first human player finishes (`D_0043EEC0.x44 >= 1` and
     `x44 < D_004B25A0.x288`).
   - Computes remaining time from the game's own 60 Hz race clock (`D_0043EEC0.x8`) minus the
     earliest non-zero human finish tick (`D_0043EEC0.x1C[0..humans-1]`): pauses automatically
     when paused, runs at exact real-time speed at 60-240 fps, and resets automatically on
     restart or new level with zero stale state.
   - If all human players finish before time expires, the countdown cancels and retail's normal
     `func_0019F9B0` finish flow runs unchanged.
   - When the countdown reaches `0`, triggers `func_001B45F8(D_004B1F40, 1, 120)` (2 s wind-down
     showing `TIME UP` / `TIME UP - DNF`), then transitions cleanly to the post-race results screen
     where `func_0019FE28` ranks unfinished players behind finishers by track progress `x7A40`.
3. **Split-screen HUD display (reusing `online.c`'s `hud_text` style):**
   - Called from `func_00176ED8` (`port/patches.py`) per viewport (`view`), using `func_0023D650`
     to center and scale text cleanly for 2P horizontal, 2P vertical, and 3-4P quadrants.
   - Shows top banner (e.g. `P1 FINISHED - 0:25` / `2 FINISHED - 0:18`) on all viewports, large
     golden countdown numbers during the last `10` seconds (`10`..`1`) on **unfinished players'
     viewports only**, and red `TIME UP - DNF` (unfinished views) / `TIME UP` (finished views) on
     expiry.

Acceptance:

- `python tools/check.py docs` passes.
- `cargo test -p dhd_settings` (`settings_table_h_is_current`, `web_corpus_json_is_current`) passes.
- `dhd_core.wasm` and `build/host64-exe/dhd64.exe` build cleanly (built manually by owner).
- Manual verification in 2P, 3P, and 4P local split-screen:
  - Setting `Off` preserves retail behavior (waits for all players).
  - Setting `10s`..`45s` starts the countdown when the 1st human finishes, pauses cleanly on
    START, cancels if all humans finish in time, and transitions to results cleanly on expiry.

Out of scope: 1-player mode, online rooms (already have server-driven `finish_window`), Mosh Pit
(has its own 2-minute round timer), and Dual Slalom (already ends on 1st finish).

## Progress

- [x] 2026-12-19: audited retail finish flow (`0019F9B0.c`, `0019F210.c`, `0019FE28.c`,
  `001B45F8.c`, `001B4718.c`, `001A3220.c`), online finish banner (`port/hle/online.c`), and
  settings table (`port/render/settings/src/table.rs`, `port/hle/pc_settings.c`, `port/host/phone.c`)
- [x] 2026-12-19: confirmed design choices with owner (default `30s` with `Off` and `10s`–`45s`,
  applies to 2P/3P/4P, big `10..1` countdown on unfinished players' viewports only)
- [x] 2026-12-19: added `split_finish_timer` (`DHD_SPLIT_FINISH_TIMER`, `Off` / `10s`–`45s`,
  default `30s`, builtin `0`) in `table.rs`, `pc_settings.c`, `phone.c`, and regenerated
  `settings_table.h`
- [x] 2026-12-19: implemented `port/hle/split_finish.c` and wired `func_00176ED8` hook in
  `port/patches.py` and `port/tools/build_wasm.py`
- [x] 2026-12-19: owner built `dhd64.exe` and verified in split-screen

## Decisions

- **Default `30s` with `Off` and `10s`–`45s` in 5-second steps (`split_finish_timer` /
  `DHD_SPLIT_FINISH_TIMER`).** `builtin: "0"` keeps deterministic tool runs and the 2P `split`
  state trace byte-identical to retail.
- **Applies to all local multiplayer counts (`2P`, `3P`, and `4P`).** Excludes 1P, online rooms
  (which already have server-driven `finish_window`), Mosh Pit (`x10C == 15`), Dual Slalom
  (`x10C == 13`), and replay/attract (`x10C == 10`).
- **Big `10..1` countdown on unfinished players' viewports only.** Finished players see the top
  status banner and `TIME UP` on expiry without the center digits cluttering their finish camera.
- **Derived from `D_0043EEC0.x8` and `x1C[0..humans-1]` with zero persistent state.** Automatically
  pauses on START, runs accurately at 60–240 fps, and resets on Restart / New Level.

## Surprises

- *(None yet.)*

## Result

Done. Offline local multiplayer (`2P`, `3P`, and `4P`) now runs a configurable post-finish countdown (`split_finish_timer` / `DHD_SPLIT_FINISH_TIMER` under **REVIVED SETTINGS > Game**, `Off` and `10s`–`45s`, default `30s`, `builtin: "0"`), implemented in `port/hle/split_finish.c` and hooked in `func_00176ED8` (`port/patches.py`, `port/tools/build_wasm.py`). Verified in `dhd64.exe` without affecting 1P, online rooms, or deterministic state traces.
