// RETRO DIAMOND 9 - baseball.h
// The baseball as a drawable entity: shaded ball sprite with depth, ground
// shadow, fly-ball landing marker and a short motion trail. The ball's motion
// itself lives in gameplay/ball_physics (deterministic simulation); this module
// only presents it. The trail is sampled on the fixed simulation step, so it
// looks the same at any frame rate.
#ifndef RD9_BASEBALL_H
#define RD9_BASEBALL_H

#include "../engine/math3d.h"

#define BALL_TRAIL_LEN 6

void baseball_trail_reset(void);
// Call once per simulation step. moving=false clears the trail (ball held/dead).
void baseball_trail_update(Vec3f pos, bool moving);

void baseball_draw_shadow(Vec3f pos);             // PF_SHADOW disc on the ground (skipped very high up)
void baseball_draw_landing_marker(Vec3f ground);  // yellow/red rings where a fly ball comes down
void baseball_draw(Vec3f pos, bool withTrail);    // ball sprite (+ trail dots on MEDIUM/HIGH)

#endif
