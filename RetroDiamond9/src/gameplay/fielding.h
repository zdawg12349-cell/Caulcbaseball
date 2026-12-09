// RETRO DIAMOND 9 - fielding.h
// Defense: positioning, intercept planning, chaser/coverage assignment,
// catching, throwing, force and tag outs, user-controlled fielder input.
#ifndef RD9_FIELDING_H
#define RD9_FIELDING_H

#include "game_state.h"

void fielding_reset_positions(void);
void fielding_on_contact(void);
void fielding_update(float dt);
void fielding_assign(void);              // recompute chaser + base coverage
int fielding_cover_fielder(int base);    // fielder assigned to a base (0..3)
bool fielding_throw(int fi, int base);   // start a throw (returns false if not possible)
int fielding_nearest_to_ball(int exclude);
float fielding_throw_speed(const Fielder *f);
float fielding_throw_speed_for(const Fielder *f, float dist);   // long throws lose speed
float fielding_release_time(const Fielder *f, float dist);       // catch-to-release (crow hop on long throws)
float fielding_throw_time(const Fielder *f, float dist);         // release + flight
Vec3f fielding_ball_ground(void);
void fielding_update_entities(float dt);

#endif
