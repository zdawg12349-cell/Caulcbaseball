// RETRO DIAMOND 9 - camera.h
// Look-at camera with exponential smoothing for transitions.
#ifndef RD9_CAMERA_H
#define RD9_CAMERA_H

#include "math3d.h"

struct Camera {
    Vec3f pos;       // world position (feet)
    Vec3f target;    // look-at point
    float fovDeg;    // horizontal field of view
    // Smoothed versions (what the renderer actually uses)
    Vec3f curPos, curTarget;
    float curFov;
    bool snapNext;
};

void camera_init(Camera *c);
void camera_set(Camera *c, Vec3f pos, Vec3f target, float fovDeg);
void camera_snap(Camera *c);                     // jump to the goal next update
void camera_update(Camera *c, float dt, float stiffness);   // stiffness ~ 1/seconds
// Derived orientation for the renderer
void camera_angles(const Camera *c, int *yaw, int *pitch);

#endif
