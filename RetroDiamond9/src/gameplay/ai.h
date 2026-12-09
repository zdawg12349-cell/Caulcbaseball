// RETRO DIAMOND 9 - ai.h
// CPU decisions: pitch selection and location, swing decisions, throw
// targets, runner advancement and bullpen management, per difficulty.
#ifndef RD9_AI_H
#define RD9_AI_H

#include "game_state.h"

const DiffParams *diff_params(int d);   // tuning table for a difficulty level
void ai_choose_pitch(int *type, Vec3f *target);
void ai_batter_decide(void);             // sets g.cpuWillSwing / g.cpuSwingTime / swing params
int ai_choose_throw(int fi, float *margin);
bool ai_runner_should_advance(const Runner *r);
void ai_manage_pitcher(int side);

#endif
