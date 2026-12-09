// RETRO DIAMOND 9 - baserunning.h
// Runners: force chains, tag-ups, rounding decisions, scoring, outs on the
// bases, user advance/retreat commands.
#ifndef RD9_BASERUNNING_H
#define RD9_BASERUNNING_H

#include "game_state.h"

void runners_clear(void);
void runners_setup_from_bases(void);     // after a play: create runners standing on occupied bases
void runners_on_contact(bool flyBall);
void runners_update(float dt);
Vec3f runner_path_pos(float path);
bool runners_all_stopped(void);
int runner_at_base(int base);            // runner index standing on a base, or -1
void runners_on_catch(void);             // fly ball caught: retouch logic
void runners_on_landing(void);           // fly ball dropped: run
void runners_user_advance(int dir);      // +1 advance, -1 retreat
void runners_record_out(int ri, bool force);
float runner_time_to(const Runner *r, int base);

#endif
