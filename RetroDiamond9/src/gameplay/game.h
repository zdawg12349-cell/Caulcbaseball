// RETRO DIAMOND 9 - game.h
// Game flow: phases of a pitch/play, half-inning changes, game end,
// practice modes, cameras and the per-step update that drives everything.
#ifndef RD9_GAME_H
#define RD9_GAME_H

#include "game_state.h"

void game_init(const GameConfig *cfg);
void game_step(float dt);            // one fixed simulation step
bool game_over(void);
void game_restart(void);
const char *phase_name(int ph);
int game_batting_team(void);         // team index (0..7) batting
int game_fielding_team(void);
const PlayerData *game_current_batter(void);
const PlayerData *game_current_pitcher(void);
const char *game_batter_name(void);
const char *game_pitcher_name(void);
void game_set_banner(const char *a, const char *b, float t);
void game_change_pitcher(int side, int idx);
void game_place_defense(void);
// ball-in-play camera goal: frames the ball, every runner and a throw's target base
void game_play_camera(Vec3f *pos, Vec3f *tgt, float *fov);
void game_add_call(Vec3f pos, bool out);   // OUT / SAFE call shown at that spot

#endif
