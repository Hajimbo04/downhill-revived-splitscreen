/* Local multiplayer player names: persistent P1-P4 storage, entry UI inside REVIVED SETTINGS > Game,
   and color-coded per-viewport overhead HUD rendering (finding 291). */

#include "local_names.h"
#include "hle.h"
#include "../runtime/portable.h"
#include "settings_table.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern char D_00398C40[];  /* x5BE4: pause state */
extern char D_004B25A0[];  /* x10C: mode, x288: human count */
extern char D_0043EEC0[];  /* x488: race phase (2-4 racing) */
extern char D_002AF2C0[];  /* riders[10] (stride 0x7BD0) */
extern char D_004F3570[];  /* font state (0x20 bytes) */
extern float port_fov_x;   /* widescreen.c: glyph width scale, 1 when off */

extern void func_0023D618(int view, int *x, int *y);
extern void func_0023D650(int view, int *w, int *h);
extern void func_00222D48(int view, const float *in, float *out);
extern void func_0020FB80(int font, int x, int y, int width, int height);
extern int func_0020F860(int font, const char *text);
extern void func_0020F518(int font, int r, int g, int b, int a);
extern void func_0020F9A8(int font, int view, int x, int y, const char *text);
extern void func_0020F9F0(int font, int view, int x, int y, const char *text);
extern void func_0020F420(int font, int pass);

enum {
    LOCAL_MAX_PLAYERS = 4,
    LOCAL_NAME_MAX = SETTING_NAME_MAX, /* 12 */
    RIDER_STRIDE = 0x7BD0,
    NAME_FAR = 150, /* hands off seamlessly to retail func_001797A0's arrows at > 150.0f */
};

static const char local_letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
static const char *const slot_keys[LOCAL_MAX_PLAYERS] = {
    "local_name_1", "local_name_2", "local_name_3", "local_name_4"
};
static const char *const slot_envs[LOCAL_MAX_PLAYERS] = {
    "DHD_LOCAL_NAME_1", "DHD_LOCAL_NAME_2", "DHD_LOCAL_NAME_3", "DHD_LOCAL_NAME_4"
};
static const char *const slot_defaults[LOCAL_MAX_PLAYERS] = {"P1", "P2", "P3", "P4"};
static const char *const slot_labels[LOCAL_MAX_PLAYERS] = {
    "Player 1 (Blue):", "Player 2 (Red):", "Player 3 (Yellow):", "Player 4 (Green):"
};
static const char *const edit_titles[LOCAL_MAX_PLAYERS] = {
    "PLAYER 1 NAME", "PLAYER 2 NAME", "PLAYER 3 NAME", "PLAYER 4 NAME"
};

/* Player colors in PS2 GS 0..128 scale for overhead HUD, matching minimap and 3-4P arrows. */
static const unsigned char slot_rgb[LOCAL_MAX_PLAYERS][3] = {
    { 45,  90, 128},  /* P1: blue */
    {128,  45,  45},  /* P2: red */
    {128, 120,  20},  /* P3: yellow */
    { 35, 128,  55},  /* P4: green */
};

/* Brighter player colors for dark post-race results tables (matching retail's 88..200 highlight range). */
static const unsigned char result_rgb[LOCAL_MAX_PLAYERS][3] = {
    { 75, 140, 220},  /* P1: blue */
    {215,  75,  75},  /* P2: red */
    {220, 200,  40},  /* P3: yellow */
    { 70, 195,  85},  /* P4: green */
};

static void sanitize_name(const char *src, char *dst, size_t size)
{
    size_t k = 0;
    size_t cap = size > 0 ? size - 1 : 0;
    if (cap > LOCAL_NAME_MAX) cap = LOCAL_NAME_MAX;
    for (const char *c = src ? src : ""; *c && k < cap; c++) {
        char up = (char)(*c >= 'a' && *c <= 'z' ? *c - 32 : *c);
        if (strchr(local_letters, up)) dst[k++] = up;
    }
    dst[k] = 0;
}

static void read_raw_slot(int slot, char *out, size_t size)
{
    static HleEnv envs[LOCAL_MAX_PLAYERS];
    if (slot < 0 || slot >= LOCAL_MAX_PLAYERS) {
        if (size) out[0] = 0;
        return;
    }
    const char *v = hle_env(&envs[slot], slot_envs[slot]);
    sanitize_name(v, out, size);
}

static void save_slot(int slot, const char *value)
{
    if (slot < 0 || slot >= LOCAL_MAX_PLAYERS) return;
    char clean[LOCAL_NAME_MAX + 1];
    sanitize_name(value, clean, sizeof clean);
    host_service_host_setting_save(GADDR(slot_keys[slot]), GADDR(clean));
    host_putenv_s(slot_envs[slot], clean);
    hle_env_changed();
    hle_log("local names: P%d = \"%s\"\n", slot + 1, clean[0] ? clean : slot_defaults[slot]);
}

const char *port_local_player_name(int slot)
{
    static char bufs[LOCAL_MAX_PLAYERS][LOCAL_NAME_MAX + 1];
    if (slot < 0 || slot >= LOCAL_MAX_PLAYERS) return "P1";
    read_raw_slot(slot, bufs[slot], sizeof bufs[slot]);
    return bufs[slot][0] ? bufs[slot] : slot_defaults[slot];
}

/* ---- REVIVED SETTINGS > Game > Local Player Names sub-screens ---- */

static int edit_slot;
static int entry_pick;
static char entry[LOCAL_NAME_MAX + 1];
static char edit_row_text[64];

static void refresh_edit_row(void)
{
    int len = (int)strlen(entry);
    if (len < LOCAL_NAME_MAX)
        snprintf(edit_row_text, sizeof edit_row_text, "Name:  %s[%c]", entry, local_letters[entry_pick]);
    else
        snprintf(edit_row_text, sizeof edit_row_text, "Name:  %s", entry);
}

void local_names_open(void)
{
    host_service_text_input_end();
    edit_slot = 0;
    entry_pick = 0;
    entry[0] = 0;
}

void local_names_close(void)
{
    host_service_text_input_end();
}

const char *local_names_title(int editing)
{
    if (editing && edit_slot >= 0 && edit_slot < LOCAL_MAX_PLAYERS) return edit_titles[edit_slot];
    return "LOCAL PLAYER NAMES";
}

void local_names_build(MenuPage *p, int editing)
{
    if (!editing) {
        p->footer = GLYPH_CROSS " Edit  " GLYPH_TRIANGLE " Back";
        for (int i = 0; i < LOCAL_MAX_PLAYERS; i++)
            menu_page_value(p, slot_labels[i], port_local_player_name(i), 0);
        menu_page_row(p, "Reset All", 1);
        return;
    }
    p->footer = GLYPH_LEFT " Letter " GLYPH_RIGHT "  " GLYPH_CROSS " Add  " GLYPH_TRIANGLE " Delete";
    refresh_edit_row();
    menu_page_row(p, edit_row_text, 1);
    menu_page_row(p, "Done", 1);
    menu_page_row(p, "Clear", 1);
}

int local_names_slot(void)
{
    return edit_slot;
}

int local_names_update(MenuPage *p, int editing, int cursor)
{
    if (!editing) {
        if (cursor >= 0 && cursor < LOCAL_MAX_PLAYERS)
            p->hint = "Press Cross to edit (blank uses P1-P4)";
        else if (cursor == LOCAL_MAX_PLAYERS)
            p->hint = "Reset all four players back to P1-P4";
        else
            p->hint = NULL;
        return 0;
    }
    int action = host_service_text_input_edit(GADDR(entry), LOCAL_NAME_MAX + 1, GADDR(local_letters));
    if (action < 0) {
        host_service_text_input_end();
        menu_play("S_BACK");
        return 1;
    }
    if (action > 0) {
        save_slot(edit_slot, entry);
        host_service_text_input_end();
        menu_play("S_SELECT");
        return 1;
    }
    refresh_edit_row();
    if (cursor == 0) p->hint = "Type on keyboard, or Left/Right + Cross (A-Z, 0-9)";
    else if (cursor == 1) p->hint = "Save name (blank uses default)";
    else if (cursor == 2) p->hint = "Clear name back to default";
    else p->hint = NULL;
    return 0;
}

void local_names_step(MenuPage *p, int editing, int index, int step)
{
    (void)p;
    if (!editing || index != 0) return;
    int n = (int)(sizeof local_letters - 1);
    entry_pick = (entry_pick + step + n) % n;
    menu_page_sound(step > 0);
    refresh_edit_row();
}

int local_names_accept(MenuPage *p, int editing, int index)
{
    if (!editing) {
        if (index >= 0 && index < LOCAL_MAX_PLAYERS) {
            edit_slot = index;
            read_raw_slot(edit_slot, entry, sizeof entry);
            entry_pick = 0;
            host_service_text_input_begin();
            menu_play("S_SELECT");
            return 1;
        }
        if (index == LOCAL_MAX_PLAYERS) {
            for (int i = 0; i < LOCAL_MAX_PLAYERS; i++) save_slot(i, "");
            menu_play("S_SELECT");
            menu_page_rebuild_at(p, LOCAL_MAX_PLAYERS);
        }
        return 0;
    }
    if (index == 0) {
        int len = (int)strlen(entry);
        if (len < LOCAL_NAME_MAX) {
            entry[len] = local_letters[entry_pick];
            entry[len + 1] = 0;
            menu_play("S_SELECT");
            refresh_edit_row();
        }
        return 1;
    }
    if (index == 1) {
        save_slot(edit_slot, entry);
        host_service_text_input_end();
        menu_play("S_SELECT");
        return 0;
    }
    if (index == 2) {
        entry[0] = 0;
        save_slot(edit_slot, "");
        host_service_text_input_end();
        menu_play("S_SELECT");
        return 0;
    }
    return 1;
}

int local_names_back(MenuPage *p, int editing)
{
    (void)p;
    if (!editing) return -1; /* leave LOCAL_NAMES back to REVIVED SETTINGS > Game */
    size_t n = strlen(entry);
    if (n > 0) {
        entry[n - 1] = 0;
        menu_play("S_BACK");
        refresh_edit_row();
        return 1;
    }
    host_service_text_input_end();
    menu_play("S_BACK");
    return 0;
}

/* ---- Split-screen overhead HUD rendering ---- */

void port_local_names_hud(int view)
{
    /* Offline local multiplayer only (2P, 3P, 4P). Online always runs with x288 == 1. */
    int humans = *(const int *)(D_004B25A0 + 0x288);
    if (humans < 2) return;
    if (humans > LOCAL_MAX_PLAYERS) humans = LOCAL_MAX_PLAYERS;

    int mode = *(const int *)(D_004B25A0 + 0x10C);
    if (mode == 10) return;  /* replay / attract demo */

    int phase = *(const int *)(D_0043EEC0 + 0x488);
    if ((unsigned)(phase - 2) >= 3u) return;  /* active racing only */
    if (*(const int *)(D_00398C40 + 0x5BE4) != 0) return;  /* paused */

    static HleEnv names_env;
    const char *names = hle_env(&names_env, "DHD_NAMES");
    if (names && !dhd_stricmp(names, "off")) return;
    int name_width = names && !dhd_stricmp(names, "large") ? 400
                   : names && !dhd_stricmp(names, "medium") ? 320 : 240;

    int cx = 0, cy = 0, w = 0, h = 0, drawn = 0;
    func_0023D618(view, &cx, &cy);
    func_0023D650(view, &w, &h);
    if (w <= 0 || h <= 0) return;

    /* Scale labels down in narrow viewports (2P vertical, 3-4P quadrants) to avoid clutter. */
    if (w < 400) name_width = name_width * 70 / 100;
    int y_lift = h < 160 ? 11 : 16;

    uint8_t *pen = (uint8_t *)D_004F3570, kept[0x20];
    memcpy(kept, pen, sizeof kept);

    for (int slot = 0; slot < humans; slot++) {
        if (slot == view) continue;  /* never draw over this viewport's own rider */
        const char *rider = D_002AF2C0 + (size_t)slot * RIDER_STRIDE;
        if (*(const int *)(rider + 0x7A5C) != 1) continue;
        const char *body = *(const char *const *)(rider + 0x792C);
        if (!body) continue;

        const char *label = port_local_player_name(slot);
        if (!label || !label[0]) continue;

        float at[4] __attribute__((aligned(16)));
        float base[4] __attribute__((aligned(16)));
        float screen[4] __attribute__((aligned(16)));
        memcpy(at, body + 0x10, sizeof at);
        func_00222D48(view, at, base);
        at[2] += 3.25f;
        func_00222D48(view, at, screen);
        if (!(base[2] >= 1.0f && base[2] <= (float)NAME_FAR && screen[2] >= 1.0f)) continue;

        float local_x = base[0] - (float)(cx - w / 2);
        float local_y = screen[1] - (float)(cy - h / 2);
        float base_y = base[1] - (float)(cy - h / 2);
        if (!(local_x >= 0.0f && local_x < (float)w &&
              base_y >= 0.0f && base_y < (float)h &&
              local_y >= 0.0f && local_y < (float)h))
            continue;

        int x = (int)((float)(w / 2) + (local_x - (float)(w / 2)) / port_fov_x);
        int y = (int)local_y - y_lift;
        func_0020FB80(0, name_width, name_width * 3 / 4, -name_width * 102 / 320, -name_width * 24 / 320);
        int half_width = (func_0020F860(0, label) + 31) / 32;
        if (local_x - (float)half_width * port_fov_x < 1.0f ||
            local_x + (float)half_width * port_fov_x >= (float)(w - 1) ||
            y < 1)
            continue;

        func_0020F518(0, 0, 0, 0, 128);
        func_0020F9F0(0, view, x - 1, y, label);
        func_0020F9F0(0, view, x + 1, y, label);
        func_0020F9F0(0, view, x, y - 1, label);
        func_0020F9F0(0, view, x, y + 1, label);
        func_0020F518(0, slot_rgb[slot][0], slot_rgb[slot][1], slot_rgb[slot][2], 128);
        func_0020F9F0(0, view, x, y, label);
        drawn = 1;
    }

    memcpy(pen, kept, sizeof kept);
    for (int i = 0; drawn && i < 4; i++) func_0020F420(0, i);
}

/* ---- Results & leaderboard helpers (finding 292) ---- */

static int local_human_slot(const void *rider_ptr)
{
    if (!rider_ptr) return -1;
    if (*(const int *)(D_004B25A0 + 0x288) < 2) return -1;  /* 1P and online stay untouched */
    const char *r = (const char *)rider_ptr;
    if (*(const int *)(r + 0x7A5C) != 1) return -1;  /* AI keeps retail character name */
    int slot = *(const int *)(r + 0x7978);
    return (slot >= 0 && slot < LOCAL_MAX_PLAYERS) ? slot : -1;
}

const char *port_local_rider_name(const void *rider, const char *fallback)
{
    int slot = local_human_slot(rider);
    return slot >= 0 ? port_local_player_name(slot) : fallback;
}

void port_local_result_color(const void *rider, int alpha, int r, int g, int b)
{
    int slot = local_human_slot(rider);
    if (slot >= 0) {
        func_0020F518(0, result_rgb[slot][0], result_rgb[slot][1], result_rgb[slot][2], alpha);
        return;
    }
    func_0020F518(0, r, g, b, alpha);
}

void port_local_result_name(int font, int x, int y, const void *rider, const char *fallback,
                            int max_w, int sx, int sy, int ox, int oy)
{
    const char *name = port_local_rider_name(rider, fallback);
    if (!name) name = "";
    int px_w = (func_0020F860(0, name) + 15) / 16;
    if (max_w > 0 && px_w > max_w) {
        int scaled_sx = sx * max_w / px_w;
        int scaled_ox = ox * max_w / px_w;
        func_0020FB80(0, scaled_sx, sy, scaled_ox, oy);
        func_0020F9A8(0, font, x, y, name);
        func_0020FB80(0, sx, sy, ox, oy);
        return;
    }
    func_0020F9A8(0, font, x, y, name);
}
