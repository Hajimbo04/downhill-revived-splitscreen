# 293: Split-screen Career & Arcade modes with Grand Prix standings and podium cutscene

Status: in progress

Branch `main`, started 2026-12-19.

## Goal and acceptance

In the retail PS2 game, local multiplayer (`D_004B25A0.x288 >= 2`) only exposes **Arcade**
(`x10C = 4`) and **Custom Career** (`x10C = 6..9`) in **2-player** mode (`func_001EDD28`), hides
them in 3–4 player mode, and restricts **Super Career** (`x10C = 3`) and all four **Specialized
Careers** (`0` Mountain Cross, `1` Technical Downhill, `2` Freeride, `5` Freestyle) to 1-player
mode. Retail's 2-player career save table (`D_004225A0 + 0x11A88`, indexed by `(x10C - 4) * 0x50`
in `00194A10.c`, `001947B0.c`, `00194940.c`, `00194968.c`) only has slots for `x10C >= 4`, so
reusing it for `x10C = 0..3` would write negative offsets and corrupt 1-player character saves.

Goal: bring a complete, couch-friendly **Split-Screen Career & Arcade** tournament experience to
**2P, 3P, and 4P offline local split-screen** (`D_004B25A0.x288 >= 2`), combining tour mode
selection, Grand Prix cumulative points, a post-race standings table, and the retail podium ending
cutscene — without touching 1-player mode, online rooms, PS2 memory card saves (`D_004225A0`), or
deterministic state traces:

1. **Port-rendered Setup Page (`Option C`, `port/hle/split_career.c` via `menu_page.c`):**
   - Expose a `CAREER / ARCADE` row at index 3 of the Multiplayer Mode Menu (`func_001EDD28` in
     `src/unsorted/001EB1D8.cpp`, patched via `port/patches.py`) for all `x288 >= 2` (2P, 3P, and
     4P; 2P keeps `Custom Career` and `Dual Slalom` below it, 3P–4P shows `Single Event`, `Mosh
     Bowl`, `Super Jump`, `CAREER / ARCADE`).
   - Selecting `CAREER / ARCADE` opens a dedicated `menu_page.c` setup screen displaying:
     - **Mode:** `< SUPER CAREER (24) >`, `< ARCADE (13) >`, `< FREERIDE CAREER (7) >`,
       `< MOUNTAIN CROSS (7) >`, `< TECH DOWNHILL (7) >`, `< FREESTYLE CAREER (6) >`.
     - **AI Racers:** `< ON (Fill Grid) >` (default) / `< OFF (Humans Only) >` (locked to `OFF
       (Trick Mode)` when Freestyle is selected).
     - **Start At:** `< Race 1 - ... >` .. `< Race N - ... >` (defaults to Race 1; uses retail's
       `func_001821E8(mode, idx)` track table and `D_0026EFE8[]` track names so couch groups can
       start fresh or jump into any leg of a tour).
     - **START TOUR:** initializes the RAM-only session state, configures `D_004B25A0` (`x10C`,
       `x110 = 1`, `xB174`, `x2A0`), and launches retail Multiplayer Rider Select (`func_0018B4C8`).
     - Footer displays active local player names (`port_local_player_name(0..humans-1)`).
2. **RAM-Only Session Progression & Retail Save Isolation (v1):**
   - Store all active tournament state in `port/hle/split_career.c` RAM (`SplitCareerState`):
     active flag, `mode` (`0..5`), `num_players` (`2..4`), `ai_enabled`, `race_idx`, `total_races`,
     `race_scored` guard, and per-competitor cumulative standings (keyed by human slot `0..3` for
     humans so duplicate characters stay completely separate, plus character ID for AI riders).
   - Redirect retail career-progress/track-lookup helpers (`func_00194A10`, `func_00194968`,
     `func_00194940`, `func_001947B0`, `func_00194898`, `func_0014E460`, `func_0014EB08`,
     `func_0014DE90`, `func_001B7198`) to `split_career.c` whenever `port_split_career_active()` is
     true, so `D_004225A0` is never written with negative offsets or corrupted.
   - Skip 1P-only money, Bike Shop, and Rank/Sponsor upgrade popups (`func_0014F300`) in 2P–4P
     tours (tracked as a future roadmap note in `kanban.md`).
3. **Grand Prix Advancement & Scoring (`A1`):**
   - **Always advance:** every completed race qualifies to move to the next event (no 1P Top-3 /
     12-point / Final-Race-1st retry lockouts).
   - **Placement points** awarded once per race on completion (all humans finish or Finding 290's
     Finish Timer expires) and accumulated across the tour:
     - Race modes (`FR`, `MX`, `TD`, `Super`, `Arcade`): ranked by race finish order.
     - **Freestyle Career (`x10C = 5`, 6 courses):** bypasses retail's 1P-only checklist
       (`func_00168DB0` / `func_00168F70`) and runs each course as a 2P–4P competitive trick battle
       (all humans ride down the course, ranked by descending trick score `rider->x661C`).
     - **P1 Grand Prix points spread:** `15, 12, 10, 8, 6, 5, 4, 3, 2, 1` for 1st–10th (confirmed by
       owner), also reflected in the Standard Race Results `Points` column via `func_00194430`.
4. **Post-Race Results → Cumulative Standings Screen → Next Race / Retry:**
   - Route 2P, 3P, and 4P career finishes (`D_004B25A0.x110 == 1 && x288 >= 2`) cleanly through the
     post-race results screen (`D_0037FD70` in `001BA3B8.c`, showing P1–P4 custom names & colors
     from Finding 292, hiding 1P cash rewards).
   - After results, display a full-screen port-drawn **TOUR STANDINGS** page (`menu_page.c`)
     showing cumulative rank, player/AI name (human rows in P1 Blue / P2 Red / P3 Yellow / P4 Green
     colors), last-race points (`+N`), total points, and wins, with actions:
     - **`NEXT RACE: <Track Name>`** (or **`PROCEED TO PODIUM CEREMONY`** after the final race)
     - **`RETRY RACE`** (reverts last race's points and reloads the current track)
     - **`QUIT TO MENU`** (ends the tour cleanly and returns to the Main Menu)
5. **Retail Podium & Leaderboard Ending Cutscene (`func_0014EFA0`, `func_001508D8`, `x10C = 0x14`):**
   - After the final race, trigger retail's podium cutscene (`x2A0 = 0x1D` Super, `0x1F` Arcade,
     `0x1E` Specialized/Freestyle; `D_003817BC[0] = sc.mode`; `x10C = 0x14` which `func_001B74E8`
     automatically renders full-screen single-camera with `x288 = 0`).
   - Populate all 5 podium spots (`func_00150E30`) from the **overall cumulative standings Top 5**
     (and allow all 2–4 Freestyle finishers onto the podium instead of retail's 1-character cap in
     `func_001508D8`).
   - Overlay a clean **FINAL TOUR STANDINGS** banner during the podium celebration showing the top
     human players' custom names and final point totals (distinguishing players even if two picked
     the same character), and exit cleanly back to the Main Menu when dismissed (suppressing 1P
     unlock popups on `D_00380D00`).

Acceptance:

- `python tools/check.py docs` passes.
- `dhd_core.wasm` (`strict link: ok`, `offset scan: clean`) and `build/host64-exe/dhd64.exe` build
  cleanly (built manually by owner).
- Manual verification in 2P, 3P, and 4P split-screen:
  - `CAREER / ARCADE` opens from the Multiplayer menu; all 6 tours (`Super Career`, `Arcade`,
    `Freeride`, `Mountain Cross`, `Technical Downhill`, `Freestyle`), `AI Racers` toggle (default
    ON), and `Start At` selector work cleanly.
  - Racing advances track-to-track with cumulative points, player-colored standings rows, working
    `RETRY RACE` (no duplicate points), and working `QUIT TO MENU` / pause `RESTART`.
  - Freestyle Career runs competitively for 2P–4P ranked by trick score without 1P checklist stalls.
  - Completing the final race launches the full-screen retail Podium cutscene with the overall Top
    5 riders, custom-name final standings overlay, and clean return to the Main Menu.
  - 1-player Career/Arcade, Single Event, Online rooms, and PS2 memory card saves stay completely
    untouched.

Out of scope: 1-player Career/Arcade, money / Bike Shop / upgrades / ranks in multiplayer (noted in
`kanban.md` for future work), disk save/resume `mp_career.dat` (v2, noted in `kanban.md`), Custom
Career (`6..9`) editor changes, and online rooms.

## Progress

- [x] 2026-12-19: audited retail Career/Arcade menus, track tables, save layout, Freestyle mode,
  post-race results, and podium cutscene (`001EB1D8.cpp`, `001821E8.c`, `001822D8.c`, `0014DE90.c`,
  `0014E460.c`, `0014EB08.c`, `0014EFA0.c`, `001508D8.cpp`, `00168DB0.c`, `00168F70.c`,
  `00194430.c`, `00194A10.c`, `0019F9B0.c`, `001BA3B8.c`, `001B7198.cpp`)
- [x] 2026-12-19: reviewed UX options in `z_hazim test/split-screen-career-arcade-ux.md` and
  confirmed choices with owner (Option C setup page, A1 Grand Prix rules, combined scope with
  standings & podium cutscene, include Freestyle, AI toggle default ON, unified 2P–4P, v1 RAM-only)
- [x] 2026-12-19: confirmed P1 Grand Prix points table (`15, 12, 10, 8, 6, 5, 4, 3, 2, 1`) and
  Freestyle competitive trick-battle rules with owner
- [x] 2026-12-19: implemented `port/hle/split_career.h` and `port/hle/split_career.c` (Option C
  setup page, RAM tour state, P1 Grand Prix scoring, Freestyle trick ranking, lossless retry undo,
  self-drawn Tour Standings page, and podium final-standings overlay)
- [x] 2026-12-19: wired `hle/split_career.c` into `port/tools/build_wasm.py` and build-time patches
  across 23 retail units in `port/patches.py` (all 23 patch patterns verified matching cleanly)
- [x] 2026-12-20: owner built `dhd64.exe` and verified core Split-Screen Career & Arcade flow works end-to-end (further UX/gameplay polish pending)

## Decisions

- **Option C setup page via `menu_page.c`.** Gives 2P–4P players one clean screen for Mode (all 6
  tours), AI Racers toggle (default ON), Start At race selector, and active P1–P4 names, without
  fighting retail's 1P-only Career submenu layout.
- **Grand Prix always-advance rules (`A1`) & P1 points spread (`15, 12, 10, 8, 6, 5, 4, 3, 2, 1`).**
  Every race awards placement points across 1st–10th and advances to the next track so every finish
  matters in 2P–4P + AI tours and couch groups never stall on 1P qualifying/final-race gates.
- **Combined scope (modes + cumulative standings + podium cutscene).** Keeps the entire tour loop
  cohesive in one module (`port/hle/split_career.c`).
- **Freestyle Career (`x10C = 5`) as 2P–4P competitive trick battle.** Retail `x10C = 5` only
  checked P1 (`x50130[0]`) against a solo goal checklist; running the 6 Freestyle courses ranked by
  descending trick score (`x661C` minus penalties via `func_001301B8`) makes it genuinely
  competitive for 2–4 players.
- **v1 session state in RAM only.** Avoids writing negative offsets into retail's 2P save table
  (`D_004225A0 + 0x11A88`, valid only for `x10C >= 4`) and keeps PS2 memory card saves untouched;
  disk save/resume (`mp_career.dat`) and money/Bike Shop/ranks are deferred to future cards.
- **Unified 2P–4P support (`G1`).** All 6 tours work identically across 2P, 3P, and 4P while
  leaving 1P byte-identical for state traces.

## Surprises

- **Retail's 2P career save helpers (`00194A10.c`, `001947B0.c`, `00194940.c`, `00194968.c`)
  compute `(x10C - 4) * 0x50 + 0x11A88`.** Calling them for `x10C = 0..3` (`MX`, `TD`, `FR`,
  `Super Career`) would index backwards into 1P character saves. Keeping all 2P–4P tour state in
  port RAM completely eliminates this hazard.
- **Retail's podium cutscene (`func_001B74E8` for `x10C == 20`) already sets `x288 = 0`**, so it
  renders full-screen single-camera automatically even after a 2P–4P split-screen race; we only
  need to preserve `num_players` in our RAM state and relax `func_001508D8`'s 1-character cap for
  Freestyle (`x10C == 5`).

## Result

*(Pending implementation and verification.)*
