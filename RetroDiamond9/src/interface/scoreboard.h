// RETRO DIAMOND 9 - scoreboard.h
// Line score (inning-by-inning), box score pages and the texture shown on
// the 3D scoreboard in right-center field.
#ifndef RD9_SCOREBOARD_H
#define RD9_SCOREBOARD_H

#include "../gameplay/baseball_rules.h"

void scoreboard_draw_line(int cx, int y, const RulesState *r, const int teams[2]);
void scoreboard_draw_box(const RulesState *r, const int teams[2], int side);
void scoreboard_update_texture(const RulesState *r, const int teams[2], bool live);

#endif
