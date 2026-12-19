# 292: Local multiplayer player names on results & leaderboard screens

Status: current
Checked: 2026-12-19

Branch `main`, started 2026-12-19.

## Goal and acceptance

Finding 291 added persistent P1–P4 local multiplayer names (`port_local_player_name(slot)` in
`port/hle/local_names.c`) for the overhead HUD and post-finish countdown banner, but the retail
post-race results and standings tables still print the chosen character's name (e.g. `COSMO`,
`KALOLO`) via `func_00158668` / `func_00158650`. When multiple players pick the same character or
just want to see who won at a glance, the results table should display their local player names.

Audit of all `func_00158668` and `func_00158650` callers in `src/unsorted/` identified five
results/standings drawing sites:

1. **`func_001A2EF8` (`src/unsorted/001A2EF8.c`)** — Standard Race Results table (Freeride,
   Technical Downhill, Mountain Cross; columns: Rank `x=30`, Name `x=70`, Time `x=148`, Top Speed
   `x=250`, Tricks `x=340`, Points `x=414`).
2. **`func_0015FF38` (`src/unsorted/0015FF38.c`)** — Mosh Pit `COMBAT RESULTS` table (Name
   `x=0x82`, Score `x=0xE6`, Hits `x=0x158`).
3. **`func_001A3E08` (`src/unsorted/001A3E08.c`)** — Career / Championship Standings table (Name
   `x=0x46`, Points `x=0xAA`, ready for future Split-Screen Career & Leaderboard).
4. **`func_001A46A0` (`src/unsorted/001A46A0.c`)** — Dual Slalom Results table (2P head-to-head;
   Name `x=70`, Time `x=140`).
5. **`func_001C2AE8` (`src/unsorted/001C2AE8.c`)** — Pre-race starting lineup overlay (`Lane %d %s`
   during Career/Arcade flyby).

Goal: display each human player's local multiplayer name (`port_local_player_name(slot)`) on all
five screens in offline 2P–4P split-screen (`D_004B25A0.x288 >= 2`), leaving 1P, online rooms, AI
riders, and deterministic state traces untouched:

1. **Shared lookup & safe-width draw helper (`port/hle/local_names.c`):**
   - `const char *port_local_rider_name(const void *rider, const char *fallback)` returns the human
     player's local name when `D_004B25A0.x288 >= 2 && rider->x7A5C == 1`, or `fallback` otherwise
     (1P, online, and AI riders keep their retail character names).
   - Optional auto-shrink (`func_0020F860`) when drawing the Name column so 10–12 character custom
     names never overlap the adjacent Time / Score column (`x=148` / `x=140` / `x=0xE6`).
   - Optional player-slot row/name coloring (P1 Blue, P2 Red, P3 Yellow, P4 Green) vs. retail's
     uniform green highlight `(88, 152, 73)` (pending owner confirmation).
2. **Build-time patches (`port/patches.py`):**
   - Patch `001A2EF8.c`, `0015FF38.c`, `001A3E08.c`, `001A46A0.c`, and `001C2AE8.c` to call the
     shared helper (`src/` stays matching).

Acceptance:

- `python tools/check.py docs` passes.
- `dhd_core.wasm` and `build/host64-exe/dhd64.exe` build cleanly (built manually by owner).
- Manual verification in 2P, 3P, and 4P split-screen:
  - Standard Race Results and Mosh Pit Combat Results show each human player's custom name (or
    fallback) cleanly aligned without overlapping the Time/Score column, while AI riders keep their
    character names.
  - 1-player mode stays completely unchanged.

Out of scope: 1-player mode, online results screen (already has its own `online.c` results card),
and Split-Screen Career mode enablement itself (tracked separately on the roadmap).

## Progress

- [x] 2026-12-19: audited all `func_00158668` and `func_00158650` callers across `src/unsorted/`
  (`001A2EF8.c`, `0015FF38.c`, `001A3E08.c`, `001A46A0.c`, `001C2AE8.c`)
- [x] 2026-12-19: confirmed design choices with owner (Option A player-colored rows, Option A
  `P1`–`P4` fallback when blank, auto-shrink wide names so they never overlap Time/Score)
- [x] 2026-12-19: added `port_local_rider_name`, `port_local_result_color`, and
  `port_local_result_name` in `port/hle/local_names.h` / `local_names.c` and patched
  `001A2EF8.c`, `0015FF38.c`, `001A3E08.c`, `001A46A0.c`, and `001C2AE8.c` in `port/patches.py`
- [x] 2026-12-19: owner built `dhd64.exe` and verified in split-screen

## Decisions

- **Color each human player's results row in their player color (Option A).** P1 Blue, P2 Red,
  P3 Yellow, P4 Green (matching the minimap and overhead HUD), while AI rows keep retail's muted
  `(80, 100, 80)` and 1P/online keep retail's `(88, 152, 73)`.
- **Show `P1`–`P4` when a player's name slot is blank (Option A).** Reuses
  `port_local_player_name(slot)` directly for consistency across overhead HUD, countdown banner,
  and results tables.
- **Auto-shrink wide names (`func_0020F860`).** If a 10–12 character custom name exceeds the
  column's pixel budget (`72` px standard results, `94` px combat/career, `64` px dual slalom),
  scale horizontal glyph width (`sx`, `ox`) proportionally and restore immediately after drawing.

## Surprises

- *(None yet.)*

## Result

Done. Offline local multiplayer (`2P`, `3P`, and `4P`) now displays each human player's custom name (or `P1`–`P4` fallback) in their player color (**P1 Blue, P2 Red, P3 Yellow, P4 Green**) with automatic width scaling on the standard race results (`001A2EF8.c`), Mosh Pit combat results (`0015FF38.c`), career standings (`001A3E08.c`), Dual Slalom results (`001A46A0.c`), and pre-race starting lineup (`001C2AE8.c`) via `port/hle/local_names.c` and `port/patches.py`. Verified in `dhd64.exe` without affecting 1P, online rooms, AI riders, or deterministic state traces.
