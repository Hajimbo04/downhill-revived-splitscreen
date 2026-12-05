# 285: 3-4 player split-screen: every race track and AI opponents

Status: current
Checked: 2026-12-06

Branch `feat/split-screen-ai-and-tracks` from `main` 15f0cccc, started 2026-11-30.

## Goal and acceptance

In the original PS2 game, 3-4 player split-screen races offered only a fixed five tracks
(`0x020001C2` in `func_00193F38`), hid the `RACE (no AI)` row on Single Event's race-type menu
(`func_001EF0E0`, menu 11) and spawned zero computer riders (`func_001B89C8` had branches for 1 and
2 players only). Commit 996a91e4 (finding 095) replaced the fixed five-track mask with the save's
unlocked tracks (`D_004225A0 + 0x12114`).

Goal: in 3-4 player local split-screen (`D_004B2828[0] >= 3`):

1. **Every race track is unlocked** in the front-end track picker (`func_001F8CA8`) and the in-race
   pause menu's `NEW LEVEL` picker (`func_0015CAE0`, `func_0015CC90`) without changing the save or
   requiring `Unlock All`: `func_00193F38` ORs `0x035FFFFF` (all 24 race tracks: tracks 0-20, 22,
   24 and 25, leaving out 21 Dual Slalom and 23 Mosh Pit) whenever `D_004B2828[0] >= 3`.
2. **Computer riders fill the track's start grid** in `RACE` (`xB174 == 0`), and `RACE (no AI)`
   (`xB174 == 1`, row 1 of menu 11 `func_001EF0E0`) is enabled at 3-4 players just as at 2 players
   so players can choose either in the game's own Single Event menu:
   - `func_001B89C8` (`src/unsorted/001B7198.cpp`) adds the 3-4 player branch using the track
     classes of `func_00182290` (finding 123's start-gate limits: 10 for class 2, 8 for class 1, 6
     for class 0 and track 23): `10 - o->x288`, `8 - o->x288` and `6 - o->x288` AI riders (6, 4 or
     2 AI at 4 players; 7, 5 or 3 AI at 3 players), or 0 when `xB174 != 0` (`RACE (no AI)`) or in
     no-AI modes.
   - `func_0011AEC0` (`src/unsorted/0011AEC0.c`) populates `world->x50164` (`order[10]`) with all
     `x288` human pointers (`(&world->x50130)[0..x288-1]`) before the AI pointers
     (`world->x50140[0..x358-1]`) at 3-4 players, fixing the retail loop that put only human 0 into
     `x50164` and made `func_0011B030` write `game->riders[-1]` when swapping humans 1-3 with AI.
   - `func_0019FE28` (`src/unsorted/0019FE28.c`) computes track progress `x7A40` from
     `D_003B2270.x4F50` / `x4F54` at race end when `D_004B2828[0] >= 3` (where the 2-player
     progress-bar update `func_00179338` does not run), so unfinished AI riders receive accurate
     estimated finish times on the results screen (`func_001A3220`, `func_001A30B8`).
   - `func_00147170` (`src/unsorted/001460D0.c`) bounds its copy of `D_002AF2C0.x50130[]` into
     `team->xD08[4]` at `team->xD18 < 4`, so 4-player races with AI no longer overrun into
     `x50140[]` (the AI pointers immediately after `x50130[4]`) and corrupt `D_00372650`.

Out of scope: 1-player and 2-player modes (left byte-identical for state traces), Dual Slalom (21,
two start gates, finding 166) and online rooms.

## Progress

- [x] 2026-11-30: audited all `x288 >= 3` / `< 3`, AI controller, start-grid, HUD and results sites
- [x] 2026-11-30: patched `00193F38.c`, `001EB1D8.cpp`, `001B7198.cpp`, `0011AEC0.c` and `0019FE28.c` in `port/patches.py`
- [x] 2026-12-05: patched `func_00147170` (`001460D0.c`) in `port/patches.py` to bound `team->xD08[4]` at 4 humans; verified 4P with AI on Red Pass FR, Mt. Quintanaroo FR, Zorkovaska MX and Mt. Liddellroch MX
- [x] 2026-12-06: verified post-race finish UI across 2P, 3P and 4P (pops up after all human racers finish, matching PS2 retail) and clean 4P Mt. Midoule MX run

## Decisions

- **In-game toggle uses Menu 11's existing `RACE` / `RACE (no AI)` rows.** The retail Single Event
  menu (`func_001EF0E0`, `D_002759F0`) already has both rows and enables both at 2 players; at 3-4
  players retail set `disabled[1] = 1` only because 3-4 players spawned no AI. Leaving row 1 enabled
  at 3-4 players lets players pick `RACE` (with AI filling the grid) or `RACE (no AI)` (humans only)
  directly in the game's menu with no extra settings row.
- **Fixed AI fill to the track's start-gate count.** Finding 123 established that every level has
  10 (class 2), 8 (class 1) or 6 (class 0 and track 23) start places in both single-player and
  multiplayer NGP files, and `D_002AF2C0` holds 10 riders and 9 AI controllers. Filling to
  `limit - o->x288` keeps `humans + AI <= limit <= 10` on every track.
- **Gated on `x288 >= 3`.** 1-player and 2-player code paths are untouched, so `boot`, `race`,
  `race2..6`, `split` (2 players) and `memcard` state traces stay identical to the base build.

## Surprises

- **`func_0011AEC0` only placed human 0 into `world->x50164` (`order[10]`).** Its loop wrote
  `world->x50130` for `k == 0` and `world->x50140[k - 1]` for `k >= 1`. With `x288 >= 2` and AI
  present (`x358 > 0`), humans `1..x288-1` were left out of `x50164` and replaced by null entries
  past `x50140[x358 - 1]`; `func_0011B030` then failed to find `&world->racers[i]` in
  `game->riders[0..count-1]`, left `ia = -1` and wrote `game->riders[-1]` (`x50140[8]`). At
  `x288 >= 3` we index `(&world->x50130)[k]` for `k < x288` and `world->x50140[k - x288]` for
  `k >= x288`.
- **Unfinished AI finish-time estimation (`func_0019FE28`) reads `r->x7A40`, which only
  `func_00179338` updated.** At 3-4 players `func_00176ED8` does not call `func_00179338` (the
  1-2 player progress bar), leaving `x7A40` at `0.0f` for every rider; `D_003B2270.x4F50` (start Z)
  and `x4F54` (finish Z) are still initialized for every track by `func_001751C8`, so
  `func_0019FE28` computes `x7A40` from them at race end when `D_004B2828[0] >= 3`.
- **AI controllers already size their per-human arrays for 4 players.** `Obj` (`0x450` bytes at
  `D_002AF2C0 + 0x4D620`) has `Vec x110[4]` and `int x3C4[4]` (`0010C108.c`, `00112360.c`,
  `001128F0.c`), and `func_001128F0` already loops over all `D_004B25A0.x288` humans.
- **`func_00147170` copied `D_002AF2C0.x50130[]` into `team->xD08[4]` until null.** Because
  `x50140[]` (the AI rider pointers) sits immediately after `x50130[4]` in `D_002AF2C0`, retail
  always hit a null at index 4 (4-player retail had no AI). With 4 humans and AI present, the loop
  ran past `xD08[4]` into `xD18` (count/limit), `xD1C` (index) and the rest of `D_00372650`,
  causing `func_001472C8` -> `func_00146080` to dereference a null rider pointer (`0x10`) at load
  on Red Pass FR, Mt. Quintanaroo FR and Zorkovaska MX, and causing a mid-track visual glitch and
  freeze on Mt. Liddellroch MX. Bounding the loop to `team->xD18 < 4` fixes all four tracks while
  leaving 1-3 player behaviour identical.

## Result

Done (`b5147255`, `28cfd4c5`). All 24 race tracks and AI opponents work in 3-4 player local split-screen without affecting 1-2 player state traces.
