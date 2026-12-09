// RETRO DIAMOND 9 - pitching.h
// Pitch physics setup (speed, break, location error, fatigue) and the
// strike zone.
#ifndef RD9_PITCHING_H
#define RD9_PITCHING_H

#include "game_state.h"

void pitch_setup(Pitch *p, int type, Vec3f target, const PlayerData *pitcher, float fatigue, float extraError,
                 Rng *rng, float timeScale, int hand);
Vec3f pitch_pos_at(const Pitch *p, float t);
float pitch_fatigue(const PlayerData *pd, int pitches);
float pitch_type_speed(const PlayerData *pd, int type, float fatigue);
const char *pitch_name(int type);
const char *pitch_short(int type);
bool pitch_in_zone(Vec3f plate);

#endif
