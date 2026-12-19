/* Split-screen Career & Arcade tournament state, Option C setup page, Grand Prix scoring,
   cumulative standings page, and podium ending cutscene overlay (finding 293). */
#ifndef DHD_SPLIT_CAREER_H
#define DHD_SPLIT_CAREER_H

/* Tour state queries */
int port_split_career_active(void);
int port_split_career_podium_active(void);
int port_split_career_podium_count(void);
int port_split_career_mode(void);
int port_split_career_ai_enabled(void);
int port_split_career_race_index(void);
int port_split_career_total_races(void);
int port_split_career_track(void);
int port_split_career_next_track(void);
int port_split_career_points(int place);

/* Multiplayer menu (func_001EDD28) integration */
char *port_split_career_mp_label(char *retail_label, int index);
int port_split_career_setup_menu(void);  /* returns 1 if START TOUR, 0 if Back */
void port_split_career_reset(void);

/* Race lifecycle hooks */
void port_split_career_prepare_race(void *game);
void port_split_career_on_restart(void);
void port_split_career_on_finish_trigger(void);
void port_split_career_score_race(void);
void port_split_career_after_results(void);

/* Podium cutscene HUD overlay */
void port_split_career_podium_hud(void);

#endif
