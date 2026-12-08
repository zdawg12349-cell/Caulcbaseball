// RETRO DIAMOND 9 - stadium.h
// Procedurally generated low-poly ballpark ("Diamond Park") and field geometry
// queries shared with the ball physics.
//
// World coordinates (feet): home plate at the origin, +z toward center field,
// +x toward the first-base side, +y up. Spray angle phi is measured from the
// +z axis toward +x (radians): foul lines are at phi = +/-45 degrees.
#ifndef RD9_STADIUM_H
#define RD9_STADIUM_H

#include "../engine/math3d.h"
#include "../engine/renderer.h"

#define BASE_DIST 90.0f
#define MOUND_Z 60.5f
#define MOUND_HEIGHT 0.8f
#define FENCE_HEIGHT 10.0f

extern const Vec3f kBasePos[4];   // 0 = home, 1 = first, 2 = second, 3 = third

void stadium_build(void);
void stadium_draw_ground(void);
void stadium_draw_structures(void);

// Fence distance (feet) at spray angle phi (radians, |phi| <= 45 deg is fair)
float stadium_fence_dist(float phi);
float stadium_spray_angle(Vec3f p);        // atan2(x, z)
bool stadium_is_fair(Vec3f p);             // on or inside the foul lines
// Is the ground point inside the playing area (inside walls)?
bool stadium_in_play_area(Vec3f p);
float stadium_ground_height(Vec3f p);      // mound bump, else 0

// Dynamic scoreboard texture (128x32) shown on the big board in right-center.
uint16_t *stadium_scoreboard_pixels(void);
void stadium_scoreboard_dirty(void);

int stadium_poly_count(void);

#endif
