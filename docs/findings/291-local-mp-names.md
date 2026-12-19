# 291: Local multiplayer player names (entry UI & overhead HUD)

Status: current
Checked: 2026-12-19

Branch `main`, started 2026-12-19.

## Goal and acceptance

In local split-screen (`2P`, `3P`, and `4P`), players have no custom names: retail only draws
unlabeled colored arrows above distant human riders (`func_001797A0` / `func_0017B848`), and the
post-finish countdown banner (`port/hle/split_finish.c`, finding 290) falls back to `P1`–`P4`.

Online mode already provides:
- Inline gamepad + PC keyboard text entry (`port/hle/online_menu.c`, `host_service_text_input_*`,
  `SETTING_NAME_MAX = 12`).
- Per-viewport 3D-to-2D projected overhead names with 1 px black outlines (`hle_online_names` in
  `port/hle/online.c`, controlled by `Player Names:` / `DHD_NAMES`: `Off`, `Small`, `Medium`,
  `Large`).

Goal: add persistent **Local Multiplayer Player Names** (P1–P4) with an in-game entry UI and
color-coded per-viewport overhead HUD rendering:

1. **Persistent P1–P4 settings (`port/render/settings/src/table.rs`):**
   - Add four text settings `local_name_1`..`local_name_4` (`DHD_LOCAL_NAME_1`..`DHD_LOCAL_NAME_4`),
     default `""` / builtin `""` (leaving deterministic tool runs and state traces unchanged).
   - Shared helper `port_local_player_name(int slot)` in `port/hle/local_names.c` returns the
     sanitized uppercase name (`A-Z`, `0-9`, max 12 chars) or `"P1"`..`"P4"` when blank, ready for
     both the overhead HUD, `split_finish.c`, and future results/leaderboard screens.
2. **Entry UI (`REVIVED SETTINGS > Game > Local Player Names`):**
   - Sub-screen `LOCAL_NAMES` inside `port/hle/pc_settings.c` (accessible from both Main Menu and
     in-race Pause Menu) listing `Player 1 (Blue)`..`Player 4 (Green)` with their current names
     plus `Reset All`.
   - Selecting any player opens `LOCAL_NAME_EDIT` (reusing `online_menu.c`'s inline `[A]` picker +
     simultaneous PC keyboard typing via `host_service_text_input_*`, alphabet `A-Z` and `0-9`,
     max 12 chars), with `Done` and `Clear` rows, saving immediately to `dhd.ini`.
3. **Color-coded split-screen overhead HUD (`port/hle/local_names.c`):**
   - Called from `func_00176ED8` (`port/patches.py`) for offline 2P–4P races (`D_004B25A0.x288 >= 2`,
     phases 2–4, unpaused, not replay/attract).
   - Reuses the existing `Player Names:` size setting (`DHD_NAMES`: `Off`, `Small`, `Medium`,
     `Large`), scaled down for narrow (`vw < 400`) 3–4P quadrants so labels stay uncluttered.
   - Labels other active human riders only (`slot != view`, skipping AI riders), colored by player
     slot matching the 3–4P minimap and overhead arrows (P1 Blue, P2 Red, P3 Yellow, P4 Green)
     with a 1 px black outline.
4. **Post-finish countdown integration (`port/hle/split_finish.c`):**
   - Uses `port_local_player_name(first_player)` so the top banner displays e.g.
     `HAZIM FINISHED - 0:25` (or `P1 FINISHED - 0:25` when blank).

Acceptance:

- `python tools/check.py docs` passes.
- `cargo test -p dhd_settings --offline --locked` passes.
- `dhd_core.wasm` and `build/host64-exe/dhd64.exe` build cleanly (built manually by owner).
- Manual verification in 2P, 3P, and 4P split-screen:
  - Setting and clearing names in **REVIVED SETTINGS > Game > Local Player Names** works with both
    controller and PC keyboard, persists in `dhd.ini`, and falls back to `P1`–`P4` when blank.
  - Color-coded names appear cleanly above other human riders in each viewport, respect `Player
    Names:` (`Off / Small / Medium / Large`), and stay uncluttered in 3–4P quadrants.
  - Post-finish countdown banner uses the first finisher's custom name.

Out of scope: post-race results screen and Career leaderboard names (tracked separately on the
roadmap), 1-player mode, and online rooms.

## Progress

- [x] 2026-12-19: audited `online_menu.c` inline name entry, `text_input.h`, `pc_settings.c`
  sub-screens, `hle_online_names`, and `func_001797A0`; confirmed UI/UX choices with owner
- [x] 2026-12-19: added `local_name_1`..`local_name_4` (`DHD_LOCAL_NAME_1`..`DHD_LOCAL_NAME_4`)
  in `port/render/settings/src/table.rs` and blessed `dhd_settings` tests (42/42 passed)
- [x] 2026-12-19: implemented `port/hle/local_names.h` and `port/hle/local_names.c` (storage,
  `LOCAL_NAMES` / `LOCAL_NAME_EDIT` UI, color-coded overhead HUD)
- [x] 2026-12-19: wired `pc_settings.c`, `split_finish.c`, `patches.py`, and `build_wasm.py`
- [x] 2026-12-19: owner built `dhd64.exe` and verified in split-screen

## Decisions

- **Entry UI in `REVIVED SETTINGS > Game > Local Player Names` (Option A).** Accessible from both
  the Main Menu and Pause Menu without interrupting the retail Multiplayer → Rider Select → Track
  Select flow or patching `001EB1D8.cpp`.
- **Inline `[A]` picker + PC keyboard typing, `A-Z` and `0-9` alphabet (max 12 chars).** Matches
  Skuza's Online `YOUR NAME` editor while keeping controller cycling fast for local multiplayer.
- **Persist in `dhd.ini` (`local_name_1`..`local_name_4`), fallback to `P1`..`P4` when blank.**
  Shared via `port_local_player_name(int slot)` so overhead HUD, `split_finish.c`, and future
  results/leaderboard work all read one source of truth.
- **Color-coded by player slot + reuse `Player Names:` (`DHD_NAMES`) size setting.** P1 Blue, P2
  Red, P3 Yellow, P4 Green with 1 px black outline, scaled down in narrow (`vw < 400`) quadrants.

## Surprises

- *(None yet.)*

## Result

Done. Persistent P1–P4 local multiplayer names (`local_name_1`..`local_name_4` / `DHD_LOCAL_NAME_1`..`DHD_LOCAL_NAME_4`), the `REVIVED SETTINGS > Game > Local Player Names` entry UI (`port/hle/local_names.c`, `port/hle/pc_settings.c`), color-coded per-viewport overhead HUD rendering (`port_local_names_hud` hooked in `func_00176ED8`), and `split_finish.c` banner integration are built and verified in `dhd64.exe` without affecting 1P, online rooms, or deterministic state traces.
