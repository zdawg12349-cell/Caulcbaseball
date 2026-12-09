// RETRO DIAMOND 9 - batting.h
// Swing timing and contact model: timing error and vertical miss decide
// whiff / foul tip / contact, then exit velocity, launch and spray angles.
#ifndef RD9_BATTING_H
#define RD9_BATTING_H

#include "game_state.h"

void swing_reset(Swing *s);
void swing_resolve(Swing *s, const Pitch *p, const PlayerData *batter, bool lefty, bool user, int batMode,
                   float pciX, float pciY, const DiffParams *dp, Rng *rng, float timeScale);
Vec3f swing_launch_velocity(const Swing *s);
const char *swing_timing_text(float err, float perfectWin);

#endif
