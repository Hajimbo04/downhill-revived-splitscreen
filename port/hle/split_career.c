/* Split-screen Career & Arcade modes with Grand Prix standings and podium cutscene (finding 293).
   Supports 2P, 3P, and 4P offline local split-screen across all 6 retail Career/Arcade tours
   (Super Career 24, Arcade 13, Freeride 7, Mountain Cross 7, Technical Downhill 7, Freestyle 6),
   keeping all session state in port RAM so PS2 memory card saves (D_004225A0) and 1P mode stay
   completely untouched. */

#include "split_career.h"
#include "hle.h"
#include "local_names.h"
#include "menu_page.h"

#include <stdio.h>
#include <string.h>

/* Retail globals & helpers */
extern char D_004B25A0[];       /* x10C: mode, x110: career flag, x114: single-event flag, x288: humans, x2A0: track, x354: quit, x35C: active, xB174: no-AI */
extern char D_002AF2C0[];       /* riders[10] (stride 0x7BD0), x501A8: total rider count */
extern char D_00381CF0[];       /* ModeInfo[10] (stride 0x18): +0x8 qualified, +0xC career complete */
extern char D_00380770[];       /* Podium scene controller */
extern int D_003817BC[];        /* Podium mode id (= D_00380D00.xABC) */
extern char D_003F52D0[];       /* Popup manager (+0x12D closing) */
extern char D_003F53FD[];       /* Results menu closing flag */
extern char D_004B28FC[];       /* 1 = restart current track, 0 = advance to next track */
extern char D_004F3570[];       /* Font state (0x20 bytes) */
extern char *D_0026EFE8[];      /* Track display names */
extern char *D_0026EE50[];      /* Track level filenames */

extern int func_001821E8(int mode, int index);
extern int func_001822D8(unsigned int mode);
extern char *func_00158668(int rider_id);
extern float func_001301B8(void *rider);
extern void func_001BA3B8(void *game, char *name);
extern void func_0015C990(void);
extern void func_001507E8(void *podium);
extern void func_00150E30(void *podium, int rider_id, unsigned int slot);
extern void func_0023D650(int view, int *w, int *h);
extern void func_0020FB80(int font, int sx, int sy, int ox, int oy);
extern void func_0020F518(int font, int r, int g, int b, int a);
extern void func_0020F9A8(int font, int view, int x, int y, const char *text);
extern void func_0020F9F0(int font, int view, int x, int y, const char *text);
extern int func_0020F860(int font, const char *text);

enum {
    SC_MAX_COMPETITORS = 16,
    SC_RIDER_STRIDE = 0x7BD0,
    SC_MODE_COUNT = 6,
};

typedef struct {
    int mode_id;
    const char *short_name;
    const char *menu_label;
} SplitCareerMode;

static const SplitCareerMode k_modes[SC_MODE_COUNT] = {
    { 3, "SUPER CAREER",     "SUPER CAREER (24 RACES)"   },
    { 4, "ARCADE",           "ARCADE (13 RACES)"         },
    { 2, "FREERIDE CAREER",  "FREERIDE (7 RACES)"        },
    { 0, "MOUNTAIN CROSS",   "MOUNTAIN CROSS (7 RACES)"  },
    { 1, "TECH DOWNHILL",    "TECH DOWNHILL (7 RACES)"   },
    { 5, "FREESTYLE CAREER", "FREESTYLE (6 COURSES)"     },
};

/* P1 Grand Prix points spread (1st..10th) */
static const int k_gp_points[10] = { 15, 12, 10, 8, 6, 5, 4, 3, 2, 1 };

/* Human player colors matching minimap, overhead HUD, and results rows (0..128 menu_solid scale) */
static const int k_player_rgb[4][3] = {
    {  48,  92, 128 },  /* P1: blue */
    { 128,  48,  48 },  /* P2: red */
    { 128, 118,  28 },  /* P3: yellow */
    {  44, 124,  58 },  /* P4: green */
};

/* Brighter 0..255 RGB for podium overlay drawn with func_0020F518 */
static const unsigned char k_podium_rgb[4][3] = {
    {  75, 140, 220 },  /* P1: blue */
    { 215,  75,  75 },  /* P2: red */
    { 220, 200,  40 },  /* P3: yellow */
    {  70, 195,  85 },  /* P4: green */
};

typedef struct {
    int is_human;          /* 1 = human player (keyed by human_slot), 0 = AI (keyed by rider_id) */
    int human_slot;        /* 0..3 for humans, -1 for AI */
    int rider_id;          /* (x796C >> 5) - 1 (0..15) */
    int total_points;
    int last_points;
    int last_place;        /* 1..10 in most recent event, 0 if absent */
    int last_trick_score;  /* Freestyle course trick score */
    int wins;
    int prev_total_points;
    int prev_wins;
} SplitCareerEntry;

typedef struct {
    int active;
    int podium_active;
    int mode;              /* 0=MX, 1=TD, 2=FR, 3=Super, 4=Arcade, 5=Freestyle */
    int num_players;       /* 2..4 */
    int ai_enabled;        /* 1=ON (default), 0=OFF (always 0 for Freestyle) */
    int race_idx;          /* 0..total_races-1 */
    int total_races;
    int race_scored;       /* 1 once current event has been scored (prevents double award) */
    int races_completed;
    int standings_count;
    int prev_standings_count;
    SplitCareerEntry entries[SC_MAX_COMPETITORS];
} SplitCareerState;

static SplitCareerState sc;

/* Persisted setup-screen defaults across visits during the session */
static int setup_mode_idx = 0;   /* default: Super Career */
static int setup_ai = 1;         /* default: AI ON */
static int setup_start_idx = 0;  /* default: Race 1 */

static const char *mode_short_name(int mode_id)
{
    for (int i = 0; i < SC_MODE_COUNT; i++) {
        if (k_modes[i].mode_id == mode_id) return k_modes[i].short_name;
    }
    return "CAREER";
}

static const char *safe_track_name(int track_id)
{
    if (track_id >= 0 && track_id < 26 && D_0026EFE8[track_id]) {
        return D_0026EFE8[track_id];
    }
    return "TRACK";
}

static const char *entry_name(const SplitCareerEntry *e)
{
    if (e->is_human) return port_local_player_name(e->human_slot);
    if (e->rider_id >= 0 && e->rider_id < 16) {
        const char *n = func_00158668(e->rider_id);
        if (n && n[0]) return n;
    }
    return "CPU";
}

static const char *ordinal_str(int rank, char *buf, size_t size)
{
    const char *suf = "TH";
    if (rank == 1) suf = "ST";
    else if (rank == 2) suf = "ND";
    else if (rank == 3) suf = "RD";
    snprintf(buf, size, "%d%s", rank, suf);
    return buf;
}

/* ---- Public queries ---- */

int port_split_career_active(void) { return sc.active; }
int port_split_career_podium_active(void) { return sc.podium_active; }
int port_split_career_podium_count(void) { return sc.standings_count; }
int port_split_career_mode(void) { return sc.mode; }
int port_split_career_ai_enabled(void) { return sc.ai_enabled; }
int port_split_career_race_index(void) { return sc.race_idx; }
int port_split_career_total_races(void) { return sc.total_races; }

int port_split_career_track(void)
{
    if (!sc.active) return *(const int *)(D_004B25A0 + 0x2A0);
    int idx = sc.race_idx;
    if (idx < 0) idx = 0;
    if (sc.total_races > 0 && idx >= sc.total_races) idx = sc.total_races - 1;
    return func_001821E8(sc.mode, idx);
}

int port_split_career_next_track(void)
{
    if (!sc.active) return *(const int *)(D_004B25A0 + 0x2A0);
    int idx = sc.race_idx + 1;
    if (sc.total_races > 0 && idx >= sc.total_races) idx = sc.total_races - 1;
    return func_001821E8(sc.mode, idx);
}

int port_split_career_points(int place)
{
    if (place >= 1 && place <= 10) return k_gp_points[place - 1];
    return 0;
}

char *port_split_career_mp_label(char *retail_label, int index)
{
    if (index == 3) return "CAREER / ARCADE";
    return retail_label;
}

void port_split_career_reset(void)
{
    memset(&sc, 0, sizeof sc);
}

/* ---- Option C: Port-rendered Setup Page ---- */

static MenuPage setup_page;
static int setup_accepted;
static char setup_title[48];
static char setup_start_val[64];
static char setup_hint[96];

enum {
    SETUP_ROW_MODE = 0,
    SETUP_ROW_AI,
    SETUP_ROW_START,
    SETUP_ROW_GO,
};

static void setup_clamp_start(void)
{
    int total = func_001822D8((unsigned int)k_modes[setup_mode_idx].mode_id);
    if (total <= 0) total = 1;
    if (setup_start_idx < 0) setup_start_idx = total - 1;
    if (setup_start_idx >= total) setup_start_idx = 0;
}

static void setup_format_values(void)
{
    int mode_id = k_modes[setup_mode_idx].mode_id;
    int total = func_001822D8((unsigned int)mode_id);
    if (total <= 0) total = 1;
    if (setup_start_idx < 0 || setup_start_idx >= total) setup_start_idx = 0;
    int track_id = func_001821E8(mode_id, setup_start_idx);
    snprintf(setup_start_val, sizeof setup_start_val, "%s %d/%d - %s",
             mode_id == 5 ? "Course" : "Race",
             setup_start_idx + 1, total, safe_track_name(track_id));

    int humans = *(const int *)(D_004B25A0 + 0x288);
    if (humans < 2) humans = 2;
    if (humans > 4) humans = 4;
    snprintf(setup_title, sizeof setup_title, "CAREER / ARCADE (%dP)", humans);

    setup_hint[0] = 0;
    size_t pos = 0;
    for (int i = 0; i < humans; i++) {
        int n = snprintf(setup_hint + pos, sizeof setup_hint - pos,
                         "%sP%d:%s", i ? "  " : "", i + 1, port_local_player_name(i));
        if (n > 0 && pos + (size_t)n < sizeof setup_hint) pos += (size_t)n;
    }
}

static void setup_refresh(MenuPage *p)
{
    setup_format_values();
    int mode_id = k_modes[setup_mode_idx].mode_id;
    menu_page_value_set(p, SETUP_ROW_MODE, "Mode:", k_modes[setup_mode_idx].menu_label, MENU_VALUE_ARROWS);
    if (mode_id == 5) {
        menu_page_value_set(p, SETUP_ROW_AI, "AI Racers:", "OFF (Trick Mode)", MENU_VALUE_FIXED);
    } else {
        menu_page_value_set(p, SETUP_ROW_AI, "AI Racers:",
                            setup_ai ? "ON (Fill Grid)" : "OFF (Humans Only)", MENU_VALUE_ARROWS);
    }
    menu_page_value_set(p, SETUP_ROW_START, "Start At:", setup_start_val, MENU_VALUE_ARROWS);
    p->title = setup_title;
    p->hint = setup_hint;
}

static void setup_build(MenuPage *p)
{
    setup_format_values();
    int mode_id = k_modes[setup_mode_idx].mode_id;
    menu_page_value(p, "Mode:", k_modes[setup_mode_idx].menu_label, MENU_VALUE_ARROWS);
    if (mode_id == 5) {
        menu_page_value(p, "AI Racers:", "OFF (Trick Mode)", MENU_VALUE_FIXED);
    } else {
        menu_page_value(p, "AI Racers:",
                        setup_ai ? "ON (Fill Grid)" : "OFF (Humans Only)", MENU_VALUE_ARROWS);
    }
    menu_page_value(p, "Start At:", setup_start_val, MENU_VALUE_ARROWS);
    menu_page_row(p, "START TOUR", 1);
    p->title = setup_title;
    p->hint = setup_hint;
}

static void setup_step(MenuPage *p, int row, int dir)
{
    if (row == SETUP_ROW_MODE) {
        setup_mode_idx = (setup_mode_idx + dir + SC_MODE_COUNT) % SC_MODE_COUNT;
        setup_start_idx = 0;
        menu_page_sound(dir > 0);
        setup_refresh(p);
    } else if (row == SETUP_ROW_AI) {
        if (k_modes[setup_mode_idx].mode_id == 5) return;
        setup_ai = !setup_ai;
        menu_page_sound(dir > 0);
        setup_refresh(p);
    } else if (row == SETUP_ROW_START) {
        setup_start_idx += dir;
        setup_clamp_start();
        menu_page_sound(dir > 0);
        setup_refresh(p);
    }
}

static void setup_left(MenuPage *p, int row) { setup_step(p, row, -1); }
static void setup_right(MenuPage *p, int row) { setup_step(p, row, 1); }

static void setup_start_tour(MenuPage *p)
{
    int humans = *(const int *)(D_004B25A0 + 0x288);
    if (humans < 2) humans = 2;
    if (humans > 4) humans = 4;

    int mode_id = k_modes[setup_mode_idx].mode_id;
    int total = func_001822D8((unsigned int)mode_id);
    if (total <= 0) total = 1;
    if (setup_start_idx < 0 || setup_start_idx >= total) setup_start_idx = 0;

    memset(&sc, 0, sizeof sc);
    sc.active = 1;
    sc.podium_active = 0;
    sc.mode = mode_id;
    sc.num_players = humans;
    sc.ai_enabled = (mode_id == 5) ? 0 : setup_ai;
    sc.race_idx = setup_start_idx;
    sc.total_races = total;

    int track = func_001821E8(sc.mode, sc.race_idx);
    *(int *)(D_004B25A0 + 0x10C) = sc.mode;
    *(int *)(D_004B25A0 + 0x110) = 1;
    *(int *)(D_004B25A0 + 0x114) = 0;
    *(int *)(D_004B25A0 + 0x2A0) = track;
    *(int *)(D_004B25A0 + 0xB174) = sc.ai_enabled ? 0 : 1;
    func_001BA3B8(D_004B25A0, D_0026EE50[track]);

    setup_accepted = 1;
    menu_play("S_SELECT");
    menu_page_close(p);
}

static void setup_accept(MenuPage *p, int row)
{
    if (row == SETUP_ROW_GO) {
        setup_start_tour(p);
    } else {
        setup_step(p, row, 1);
    }
}

static void setup_back(MenuPage *p)
{
    setup_accepted = 0;
    menu_page_cancel(p);
}

int port_split_career_setup_menu(void)
{
    setup_accepted = 0;
    memset(&setup_page, 0, sizeof setup_page);
    setup_page.title = setup_title;
    setup_page.hints = 1;
    setup_page.build = setup_build;
    setup_page.left = setup_left;
    setup_page.right = setup_right;
    setup_page.accept = setup_accept;
    setup_page.back = setup_back;
    menu_page_run(&setup_page);
    return setup_accepted;
}

/* ---- Race lifecycle & Grand Prix scoring ---- */

void port_split_career_prepare_race(void *game_ptr)
{
    if (!sc.active) return;
    char *game = (char *)game_ptr;
    int mode = *(int *)(game + 0x10C);
    if (mode == 20) {
        /* Podium cutscene: preserve podium_active and let retail load the podium track. */
        int track = *(int *)(game + 0x2A0);
        if (track >= 0 && track < 32 && D_0026EE50[track]) {
            func_001BA3B8(game, D_0026EE50[track]);
        }
        return;
    }

    int track = port_split_career_track();
    *(int *)(game + 0x10C) = sc.mode;
    *(int *)(game + 0x110) = 1;
    *(int *)(game + 0x288) = sc.num_players;
    *(int *)(game + 0x2A0) = track;
    *(int *)(game + 0xB174) = (sc.mode == 5 || !sc.ai_enabled) ? 1 : 0;
    func_001BA3B8(game, D_0026EE50[track]);
    sc.race_scored = 0;

    /* Clear ModeInfo flags until the race ends */
    *(int *)(D_00381CF0 + sc.mode * 0x18 + 0x8) = 0;
    *(int *)(D_00381CF0 + sc.mode * 0x18 + 0xC) = 0;
}

static void revert_last_race_points(void)
{
    if (!sc.active || !sc.race_scored) return;
    sc.standings_count = sc.prev_standings_count;
    for (int i = 0; i < sc.standings_count; i++) {
        sc.entries[i].total_points = sc.entries[i].prev_total_points;
        sc.entries[i].wins = sc.entries[i].prev_wins;
        sc.entries[i].last_points = 0;
        sc.entries[i].last_place = 0;
        sc.entries[i].last_trick_score = 0;
    }
    if (sc.races_completed > 0) sc.races_completed--;
    sc.race_scored = 0;
}

void port_split_career_on_restart(void)
{
    if (!sc.active) return;
    revert_last_race_points();
    *(int *)(D_00381CF0 + sc.mode * 0x18 + 0x8) = 0;
    *(int *)(D_00381CF0 + sc.mode * 0x18 + 0xC) = 0;
}

void port_split_career_on_finish_trigger(void)
{
    if (!sc.active) return;
    int is_final = (sc.race_idx + 1 >= sc.total_races) ? 1 : 0;
    *(int *)(D_00381CF0 + sc.mode * 0x18 + 0x8) = 1;          /* A1 Grand Prix: always advance */
    *(int *)(D_00381CF0 + sc.mode * 0x18 + 0xC) = is_final;   /* Final event completed */
}

static SplitCareerEntry *find_or_add_entry(int is_human, int human_slot, int rider_id)
{
    for (int i = 0; i < sc.standings_count; i++) {
        SplitCareerEntry *e = &sc.entries[i];
        if (is_human) {
            if (e->is_human && e->human_slot == human_slot) {
                e->rider_id = rider_id;
                return e;
            }
        } else {
            if (!e->is_human && e->rider_id == rider_id) return e;
        }
    }
    if (sc.standings_count >= SC_MAX_COMPETITORS) return NULL;
    SplitCareerEntry *e = &sc.entries[sc.standings_count++];
    memset(e, 0, sizeof *e);
    e->is_human = is_human;
    e->human_slot = is_human ? human_slot : -1;
    e->rider_id = rider_id;
    return e;
}

static void sort_standings(void)
{
    for (int i = 0; i < sc.standings_count; i++) {
        for (int j = i + 1; j < sc.standings_count; j++) {
            const SplitCareerEntry *a = &sc.entries[i];
            const SplitCareerEntry *b = &sc.entries[j];
            int swap = 0;
            if (b->total_points != a->total_points) swap = b->total_points > a->total_points;
            else if (b->wins != a->wins) swap = b->wins > a->wins;
            else if (b->last_place != a->last_place) {
                int ap = a->last_place > 0 ? a->last_place : 99;
                int bp = b->last_place > 0 ? b->last_place : 99;
                swap = bp < ap;
            } else if (b->is_human != a->is_human) swap = b->is_human > a->is_human;
            else if (a->is_human && b->is_human) swap = b->human_slot < a->human_slot;
            if (swap) {
                SplitCareerEntry tmp = sc.entries[i];
                sc.entries[i] = sc.entries[j];
                sc.entries[j] = tmp;
            }
        }
    }
}

void port_split_career_score_race(void)
{
    if (!sc.active || sc.race_scored) return;

    port_split_career_on_finish_trigger();

    /* Snapshot before scoring so RETRY RACE can undo losslessly */
    sc.prev_standings_count = sc.standings_count;
    for (int i = 0; i < sc.standings_count; i++) {
        sc.entries[i].prev_total_points = sc.entries[i].total_points;
        sc.entries[i].prev_wins = sc.entries[i].wins;
        sc.entries[i].last_points = 0;
        sc.entries[i].last_place = 0;
        sc.entries[i].last_trick_score = 0;
    }

    int count = *(const int *)(D_002AF2C0 + 0x501A8);
    if (count < 0) count = 0;
    if (count > 10) count = 10;

    if (sc.mode == 5) {
        /* Freestyle Career: rank 2-4 human players by descending net trick score (001A39D8 formula). */
        typedef struct { int slot; int rider_id; int score; int race_rank; } TrickRow;
        TrickRow rows[4];
        int n = 0;
        for (int i = 0; i < count && n < 4; i++) {
            char *r = D_002AF2C0 + (size_t)i * SC_RIDER_STRIDE;
            if (*(const int *)(r + 0x7A5C) != 1) continue;
            int slot = *(const int *)(r + 0x7978);
            if (slot < 0 || slot >= 4) slot = n;
            int rid = (*(const int *)(r + 0x796C) >> 5) - 1;
            int gross = (int)(*(const float *)(r + 0x661C));
            int penalty = (int)(*(const float *)(r + 0x6634));
            int extra = (int)func_001301B8(r);
            int score = gross - penalty - extra;
            if (score < 0) score = 0;
            rows[n].slot = slot;
            rows[n].rider_id = rid;
            rows[n].score = score;
            rows[n].race_rank = *(const int *)(r + 0x798C);
            n++;
        }
        for (int i = 0; i < n; i++) {
            for (int j = i + 1; j < n; j++) {
                if (rows[j].score > rows[i].score ||
                    (rows[j].score == rows[i].score && rows[j].race_rank < rows[i].race_rank)) {
                    TrickRow t = rows[i];
                    rows[i] = rows[j];
                    rows[j] = t;
                }
            }
        }
        for (int i = 0; i < n; i++) {
            int place = i + 1;
            int pts = port_split_career_points(place);
            SplitCareerEntry *e = find_or_add_entry(1, rows[i].slot, rows[i].rider_id);
            if (!e) continue;
            e->last_place = place;
            e->last_points = pts;
            e->last_trick_score = rows[i].score;
            e->total_points += pts;
            if (place == 1) e->wins++;
        }
    } else {
        /* Standard downhill races: rank by retail finish rank x798C (1..10). */
        for (int i = 0; i < count; i++) {
            const char *r = D_002AF2C0 + (size_t)i * SC_RIDER_STRIDE;
            int is_human = (*(const int *)(r + 0x7A5C) == 1);
            int slot = is_human ? *(const int *)(r + 0x7978) : -1;
            if (is_human && (slot < 0 || slot >= 4)) slot = i < 4 ? i : 0;
            int rid = (*(const int *)(r + 0x796C) >> 5) - 1;
            int place = *(const int *)(r + 0x798C);
            int pts = port_split_career_points(place);
            SplitCareerEntry *e = find_or_add_entry(is_human, slot, rid);
            if (!e) continue;
            e->last_place = place;
            e->last_points = pts;
            e->total_points += pts;
            if (place == 1) e->wins++;
        }
    }

    sort_standings();
    sc.race_scored = 1;
    sc.races_completed++;
}

/* ---- Cumulative Standings Page (self-drawn MenuPage) ---- */

enum {
    STAND_ACT_NEXT = 0,
    STAND_ACT_RETRY,
    STAND_ACT_QUIT,
    STAND_ACT_COUNT,
};

static MenuPage standings_page;
static int stand_cursor;
static int stand_choice;
static int stand_buttons;
static int stand_repeat_btn;
static int stand_repeat_frames;
static int stand_vw = 640, stand_vh = 224;

static int SX(int x) { return x * stand_vw / 640; }
static int SY(int y) { return y * stand_vh / 224; }

static void standings_build(MenuPage *p)
{
    (void)p;
    /* Self-drawn page: zero SharedMenu rows so MenuPage doesn't draw a center box over our table. */
}

static void standings_activate(MenuPage *p, int act)
{
    stand_choice = act;
    menu_play(act == STAND_ACT_QUIT ? "S_BACK" : "S_SELECT");
    menu_page_close(p);
}

static void standings_update(MenuPage *p, int unused_cursor)
{
    (void)unused_cursor;
    int held = menu_pads_held();
    if (held < 0) return;
    int pressed = held & ~stand_buttons;
    int dirs = held & (PAD_UP | PAD_DOWN);
    stand_buttons = held;
    if (dirs && dirs == stand_repeat_btn) {
        if (++stand_repeat_frames > 24 && (stand_repeat_frames - 24) % 6 == 0) pressed |= dirs;
    } else {
        stand_repeat_btn = dirs;
        stand_repeat_frames = 0;
    }
    if (!p->armed) return;
    if (pressed & PAD_UP) {
        stand_cursor = (stand_cursor + STAND_ACT_COUNT - 1) % STAND_ACT_COUNT;
        menu_page_sound(0);
    } else if (pressed & PAD_DOWN) {
        stand_cursor = (stand_cursor + 1) % STAND_ACT_COUNT;
        menu_page_sound(1);
    } else if (pressed & PAD_CROSS) {
        standings_activate(p, stand_cursor);
    }
}

static void standings_mouse(MenuPage *p, int mx, int my, int moved, int left, int wheel)
{
    (void)moved;
    if (!p->armed) return;
    if (wheel) {
        stand_cursor = (stand_cursor + (wheel > 0 ? 1 : STAND_ACT_COUNT - 1)) % STAND_ACT_COUNT;
        menu_page_sound(wheel > 0);
    }
    /* Bottom action buttons span x=[90..550], y=166 + i*14, height=13 */
    int bx0 = SX(90), bx1 = SX(550);
    if (mx >= bx0 && mx <= bx1) {
        for (int i = 0; i < STAND_ACT_COUNT; i++) {
            int by0 = SY(165 + i * 14);
            int by1 = SY(178 + i * 14);
            if (my >= by0 && my <= by1) {
                if (stand_cursor != i) {
                    stand_cursor = i;
                    menu_page_sound(1);
                }
                if (left) standings_activate(p, i);
                break;
            }
        }
    }
}

static void standings_back(MenuPage *p)
{
    /* Prevent accidental Triangle exit; move focus to QUIT TO MENU if not already there. */
    if (stand_cursor != STAND_ACT_QUIT) {
        stand_cursor = STAND_ACT_QUIT;
        menu_page_sound(0);
    } else {
        standings_activate(p, STAND_ACT_QUIT);
    }
}

static void standings_draw(MenuPage *p)
{
    menu_draw_size(&stand_vw, &stand_vh);
    menu_draw_begin();

    MenuStyle base = menu_page_style(p, MENU_STYLE_ROW);
    MenuStyle on = menu_page_style(p, MENU_STYLE_SELECTED);
    MenuStyle off = menu_page_style(p, MENU_STYLE_OFF);
    MenuStyle st_hdr = menu_solid(menu_style(on, 108, 128, 118, 36));
    MenuStyle st_col = menu_solid(menu_style(off, 85, 86, 106, 128));
    MenuStyle st_ai = menu_solid(menu_style(base, 88, 92, 100, 96));
    MenuStyle st_val = menu_solid(menu_style(base, 88, 118, 118, 118));
    MenuStyle st_gold = menu_solid(menu_style(on, 88, 128, 120, 40));

    int is_final = (sc.race_idx + 1 >= sc.total_races);
    int is_freestyle = (sc.mode == 5);

    /* Main standings card */
    menu_draw_box(SX(44), SY(10), SX(596) - SX(44), SY(150) - SY(10), 105);

    char header[80];
    snprintf(header, sizeof header, "%s STANDINGS  (%s %d / %d)",
             mode_short_name(sc.mode),
             is_freestyle ? "COURSE" : "RACE",
             sc.race_idx + 1, sc.total_races);
    menu_draw_text(MENU_CENTRE, SX(320), SY(16), header, &st_hdr);

    /* Column headers */
    menu_draw_text(MENU_LEFT,  SX(62),  SY(31), "POS", &st_col);
    menu_draw_text(MENU_LEFT,  SX(118), SY(31), "RIDER", &st_col);
    if (is_freestyle) {
        menu_draw_text(MENU_RIGHT, SX(360), SY(31), "TRICKS", &st_col);
    }
    menu_draw_text(MENU_RIGHT, SX(438), SY(31), "LAST", &st_col);
    menu_draw_text(MENU_RIGHT, SX(512), SY(31), "TOTAL", &st_col);
    menu_draw_text(MENU_RIGHT, SX(574), SY(31), "WINS", &st_col);
    menu_draw_rect(SX(56), SY(41), SX(584) - SX(56), SY(42) - SY(41) + 1, 90, 100, 120, 96);

    /* Show up to 10 rows cleanly inside y = 44..144 */
    int shown = sc.standings_count;
    if (shown > 10) shown = 10;
    for (int i = 0; i < shown; i++) {
        const SplitCareerEntry *e = &sc.entries[i];
        int ry = 44 + i * 10;
        if (i == 0) {
            menu_draw_rect(SX(56), SY(ry - 1), SX(584) - SX(56), SY(ry + 9) - SY(ry - 1), 128, 112, 24, 28);
        } else if (e->is_human) {
            const int *c = k_player_rgb[e->human_slot & 3];
            menu_draw_rect(SX(56), SY(ry - 1), SX(584) - SX(56), SY(ry + 9) - SY(ry - 1), c[0], c[1], c[2], 22);
        }

        MenuStyle row_st = st_ai;
        if (e->is_human) {
            const int *c = k_player_rgb[e->human_slot & 3];
            row_st = menu_solid(menu_style(base, 88, c[0], c[1], c[2]));
        }

        char pos_buf[12], trick_buf[16], last_buf[16], tot_buf[16], win_buf[12];
        ordinal_str(i + 1, pos_buf, sizeof pos_buf);
        menu_draw_text(MENU_LEFT, SX(62), SY(ry), pos_buf, i == 0 ? &st_gold : &row_st);

        char name_buf[32];
        if (e->is_human) {
            snprintf(name_buf, sizeof name_buf, "%s", port_local_player_name(e->human_slot));
        } else {
            snprintf(name_buf, sizeof name_buf, "%s", entry_name(e));
        }
        MenuStyle name_st = row_st;
        int max_name_w = is_freestyle ? SX(170) : SX(235);
        int pct = 88;
        while (pct > 55 && menu_text_width(name_buf, &name_st) > max_name_w) {
            pct -= 6;
            name_st = e->is_human
                ? menu_solid(menu_style(base, pct, k_player_rgb[e->human_slot & 3][0],
                                        k_player_rgb[e->human_slot & 3][1], k_player_rgb[e->human_slot & 3][2]))
                : menu_solid(menu_style(base, pct, 92, 100, 96));
        }
        menu_draw_text(MENU_LEFT, SX(118), SY(ry), name_buf, &name_st);

        if (is_freestyle) {
            snprintf(trick_buf, sizeof trick_buf, "%d", e->last_trick_score);
            menu_draw_text(MENU_RIGHT, SX(360), SY(ry), trick_buf, &st_val);
        }
        if (e->last_points > 0) snprintf(last_buf, sizeof last_buf, "+%d", e->last_points);
        else snprintf(last_buf, sizeof last_buf, "-");
        snprintf(tot_buf, sizeof tot_buf, "%d", e->total_points);
        snprintf(win_buf, sizeof win_buf, "%d", e->wins);

        menu_draw_text(MENU_RIGHT, SX(438), SY(ry), last_buf, &st_val);
        menu_draw_text(MENU_RIGHT, SX(512), SY(ry), tot_buf, i == 0 ? &st_gold : &row_st);
        menu_draw_text(MENU_RIGHT, SX(574), SY(ry), win_buf, &st_val);
    }

    /* Action box at bottom */
    menu_draw_box(SX(90), SY(162), SX(550) - SX(90), SY(210) - SY(162), 105);

    char next_label[80];
    if (is_final) {
        snprintf(next_label, sizeof next_label, "PROCEED TO PODIUM CEREMONY");
    } else {
        int next_tid = func_001821E8(sc.mode, sc.race_idx + 1);
        snprintf(next_label, sizeof next_label, "NEXT %s: %s",
                 is_freestyle ? "COURSE" : "RACE", safe_track_name(next_tid));
    }
    const char *labels[STAND_ACT_COUNT] = {
        next_label,
        is_freestyle ? "RETRY COURSE" : "RETRY RACE",
        "QUIT TO MENU",
    };

    for (int i = 0; i < STAND_ACT_COUNT; i++) {
        int by = 166 + i * 14;
        if (i == stand_cursor) {
            menu_draw_bar(SX(98), SY(by - 1), SX(542) - SX(98), SY(by + 11) - SY(by - 1));
        }
        MenuStyle st = (i == stand_cursor)
            ? menu_solid(menu_style(on, 92, 128, 124, 56))
            : menu_solid(menu_style(base, 90, 112, 116, 120));
        int pct = 92;
        while (pct > 62 && menu_text_width(labels[i], &st) > SX(430)) {
            pct -= 6;
            st = (i == stand_cursor)
                ? menu_solid(menu_style(on, pct, 128, 124, 56))
                : menu_solid(menu_style(base, pct, 112, 116, 120));
        }
        menu_draw_text(MENU_CENTRE, SX(320), SY(by), labels[i], &st);
    }
}

static void launch_podium_cutscene(void)
{
    int mode = sc.mode;
    int podium_track = 0x1E;
    if (mode == 3) podium_track = 0x1D;
    else if (mode == 4) podium_track = 0x1F;

    sc.podium_active = 1;
    *(char *)(D_004B25A0 + 0x35C) = 0;
    *(int *)(D_004B25A0 + 0x354) = 0;
    *(int *)(D_004B25A0 + 0x2A0) = podium_track;
    D_003817BC[0] = mode;
    *(int *)(D_004B25A0 + 0x10C) = 0x14;
    D_004B28FC[0] = 0;

    func_001507E8(D_00380770);
    for (int i = 0; i < 5; i++) {
        int rid = (i < sc.standings_count && sc.entries[i].rider_id >= 0)
                  ? sc.entries[i].rider_id
                  : (sc.standings_count > 0 ? sc.entries[0].rider_id : 0);
        func_00150E30(D_00380770, rid, (unsigned int)i);
    }
    func_001BA3B8(D_004B25A0, D_0026EE50[podium_track]);
    D_003F53FD[0] = 1;
}

void port_split_career_after_results(void)
{
    if (!sc.active) return;

    /* Respect QUIT TO MENU or RETRY already chosen on retail D_0037FD70 results menu */
    if (*(const int *)(D_004B25A0 + 0x354) != 0) {
        port_split_career_reset();
        return;
    }
    if (D_004B28FC[0] != 0) {
        revert_last_race_points();
        return;
    }

    stand_cursor = STAND_ACT_NEXT;
    stand_choice = STAND_ACT_NEXT;
    stand_buttons = -1;
    stand_repeat_btn = 0;
    stand_repeat_frames = 0;

    memset(&standings_page, 0, sizeof standings_page);
    standings_page.title = "";
    standings_page.footer = GLYPH_UP " " GLYPH_DOWN " SELECT   " GLYPH_CROSS " CONFIRM";
    standings_page.build = standings_build;
    standings_page.update = standings_update;
    standings_page.mouse = standings_mouse;
    standings_page.back = standings_back;
    standings_page.draw = standings_draw;
    menu_page_run(&standings_page);

    if (stand_choice == STAND_ACT_QUIT) {
        port_split_career_reset();
        *(int *)(D_004B25A0 + 0x354) = 1;
        *(char *)(D_004B25A0 + 0x35C) = 0;
        D_003F53FD[0] = 1;
    } else if (stand_choice == STAND_ACT_RETRY) {
        revert_last_race_points();
        D_004B28FC[0] = 1;
        func_0015C990();
        D_003F53FD[0] = 1;
    } else {
        /* STAND_ACT_NEXT */
        if (sc.race_idx + 1 >= sc.total_races) {
            launch_podium_cutscene();
        } else {
            sc.race_idx++;
            int next_track = func_001821E8(sc.mode, sc.race_idx);
            *(int *)(D_004B25A0 + 0x2A0) = next_track;
            func_001BA3B8(D_004B25A0, D_0026EE50[next_track]);
            D_004B28FC[0] = 0;
            *(int *)(D_004B25A0 + 0x354) = 0;
            *(char *)(D_004B25A0 + 0x35C) = 0;
            D_003F53FD[0] = 1;
        }
    }
}

/* ---- Podium Cutscene Final Standings HUD Overlay ---- */

void port_split_career_podium_hud(void)
{
    if (!sc.podium_active || sc.standings_count <= 0) return;

    int vw = 0, vh = 0;
    func_0023D650(0, &vw, &vh);
    if (vw <= 0 || vh <= 0) return;

    char saved[0x20];
    memcpy(saved, D_004F3570, sizeof saved);

    int cx = vw / 2;
    char banner[80];
    snprintf(banner, sizeof banner, "%s CHAMPION: %s (%d PTS)",
             mode_short_name(sc.mode), entry_name(&sc.entries[0]), sc.entries[0].total_points);

    func_0020FB80(0, 300, 224, -102, -32);
    func_0020F518(0, 0, 0, 0, 170);
    func_0020F9F0(0, 0, cx + 1, 13, banner);
    func_0020F518(0, 235, 215, 45, 220);
    func_0020F9F0(0, 0, cx, 12, banner);

    int top = sc.standings_count < 5 ? sc.standings_count : 5;
    func_0020FB80(0, 224, 176, -80, -28);
    for (int i = 0; i < top; i++) {
        const SplitCareerEntry *e = &sc.entries[i];
        char pos_buf[12], line[64];
        ordinal_str(i + 1, pos_buf, sizeof pos_buf);
        snprintf(line, sizeof line, "%s  %s  -  %d PTS", pos_buf, entry_name(e), e->total_points);
        int y = 30 + i * 11;
        func_0020F518(0, 0, 0, 0, 160);
        func_0020F9A8(0, 0, 25, y + 1, line);
        if (e->is_human) {
            const unsigned char *c = k_podium_rgb[e->human_slot & 3];
            func_0020F518(0, c[0], c[1], c[2], 220);
        } else {
            func_0020F518(0, 185, 195, 185, 210);
        }
        func_0020F9A8(0, 0, 24, y, line);
    }

    memcpy(D_004F3570, saved, sizeof saved);
}
