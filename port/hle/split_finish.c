/* Local multiplayer post-finish countdown timer (finding 290).
   In offline 2P-4P split-screen races, starts a configurable countdown (REVIVED SETTINGS > Game:
   Finish Timer, DHD_SPLIT_FINISH_TIMER) when the first human player crosses the finish line.
   Uses the game's own 60 Hz race clock (D_0043EEC0.x8) minus the earliest human finish tick
   (D_0043EEC0.x1C[0..humans-1]), so it pauses automatically on START, runs accurately at
   60-240 fps, and resets cleanly on restart or new level with zero persistent state. */

#include <stdio.h>
#include <string.h>
#include "local_names.h"

extern char D_00398C40[];  /* x5BE4: pause state */
extern char D_004B25A0[];  /* x10C: mode, x288: human count */
extern char D_0043EEC0[];  /* x8: race clock, x1C[10]: finish times, x44: humans finished, x58[20]: finished flags, x488: phase */
extern char D_004B1F40[];  /* x4: race-end countdown active */
extern char D_004F3570[];  /* font state (0x20 bytes) */

extern void func_001B45F8(void *timer, int kind, int ticks);
extern void func_0023D650(int view, int *w, int *h);
extern void func_0020F588(int view, int unused, int r, int g, int b, int a);
extern void func_0020FB80(int font, int x, int y, int width, int height);
extern void func_0020F9F0(int font, int view, int x, int y, const char *text);
extern int port_split_finish_timer(void);

static void hud_text(int view, int vw, int vh, int y_pct, int size, int r, int g, int b, const char *text)
{
    int scale_x = (vw < 400) ? 68 : 100;
    int scale_y = (vh < 160) ? 75 : 100;
    int sx = 256 * size * scale_x / 100;
    int sy = 192 * size * scale_y / 100;
    int ox = -91 * size * scale_x / 100;
    int oy = -32 * size * scale_y / 100;
    int x = vw / 2;
    int y = vh * y_pct / 100;

    char saved[0x20];
    memcpy(saved, D_004F3570, sizeof saved);
    func_0020F588(view, 0, r, g, b, 128);
    func_0020FB80(0, sx, sy, ox, oy);
    func_0020F9F0(0, view, x, y, text);
    memcpy(D_004F3570, saved, sizeof saved);
}

void port_split_finish_hud(int view)
{
    int limit_sec = port_split_finish_timer();
    if (limit_sec <= 0) return;

    /* Offline local multiplayer only (2P, 3P, 4P). Online always runs with x288 == 1. */
    int humans = *(const int *)(D_004B25A0 + 0x288);
    if (humans < 2) return;
    if (humans > 4) humans = 4;

    /* Skip replay/attract (10), Dual Slalom (13, ends on 1st finish), and Mosh Pit (15, timed). */
    int mode = *(const int *)(D_004B25A0 + 0x10C);
    if (mode == 10 || mode == 13 || mode == 15) return;

    /* Only during active racing (phases 2-4) and while unpaused. */
    int phase = *(const int *)(D_0043EEC0 + 0x488);
    if ((unsigned)(phase - 2) >= 3u) return;
    if (*(const int *)(D_00398C40 + 0x5BE4) != 0) return;

    int humans_finished = *(const int *)(D_0043EEC0 + 0x44);
    if (humans_finished <= 0 || humans_finished >= humans) return;

    const int *finish_times = (const int *)(D_0043EEC0 + 0x1C);
    const unsigned char *finished_flags = (const unsigned char *)(D_0043EEC0 + 0x58);

    int finished = 0, first_player = -1, first_tick = 0;
    for (int i = 0; i < humans; i++) {
        if (!finished_flags[i]) continue;
        int ft = finish_times[i];
        if (ft <= 0) continue;
        finished++;
        if (first_player < 0 || ft < first_tick) {
            first_player = i;
            first_tick = ft;
        }
    }
    if (finished <= 0 || finished >= humans) return;

    int race_clock = *(const int *)(D_0043EEC0 + 0x08);
    int limit_ticks = limit_sec * 60;
    int remaining = (first_tick + limit_ticks) - race_clock;

    int vw = 0, vh = 0;
    func_0023D650(view, &vw, &vh);
    if (vw <= 0 || vh <= 0) return;

    int self_finished = (view >= 0 && view < humans && finished_flags[view] != 0);

    if (remaining <= 0) {
        /* Time expired: start a 2-second wind-down to the post-race results screen. */
        if (*(const int *)(D_004B1F40 + 0x04) == 0) {
            func_001B45F8(D_004B1F40, 1, 120);
        }
        hud_text(view, vw, vh, 43, 2, 128, 40, 40,
                 self_finished ? "TIME UP" : "TIME UP - DNF");
        return;
    }

    int left = (remaining + 59) / 60;
    char who[24], text[64];
    if (finished > 1) {
        snprintf(who, sizeof who, "%d FINISHED", finished);
    } else {
        snprintf(who, sizeof who, "%.12s FINISHED", port_local_player_name(first_player));
    }
    snprintf(text, sizeof text, "%s - %d:%02d", who, left / 60, left % 60);
    hud_text(view, vw, vh, 16, 1, 128, 128, 128, text);

    /* Large 10-second final countdown on unfinished players' viewports only. */
    if (left <= 10 && !self_finished) {
        snprintf(text, sizeof text, "%d", left);
        hud_text(view, vw, vh, 43, 3, 128, 110, 40, text);
    }
}
