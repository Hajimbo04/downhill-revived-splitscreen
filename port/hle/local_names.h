#ifndef DHD_LOCAL_NAMES_H
#define DHD_LOCAL_NAMES_H

#include "menu_page.h"

/* Returns the sanitized local player name for slot 0..3, or "P1".."P4" when blank. */
const char *port_local_player_name(int slot);

/* Sub-screens inside REVIVED SETTINGS > Game (port/hle/pc_settings.c). */
void local_names_open(void);
void local_names_close(void);
const char *local_names_title(int editing);
void local_names_build(MenuPage *p, int editing);
int local_names_update(MenuPage *p, int editing, int cursor);
int local_names_slot(void);
void local_names_step(MenuPage *p, int editing, int index, int step);
int local_names_accept(MenuPage *p, int editing, int index);
int local_names_back(MenuPage *p, int editing);

/* Per-viewport overhead name rendering in offline 2P-4P split-screen. */
void port_local_names_hud(int view);

#endif
