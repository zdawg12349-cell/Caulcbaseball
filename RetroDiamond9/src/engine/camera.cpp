// RETRO DIAMOND 9 - camera.cpp
#include "camera.h"

void camera_init(Camera *c) {
    c->pos = v3(0, 6, -12);
    c->target = v3(0, 3, 60);
    c->fovDeg = 60;
    c->curPos = c->pos;
    c->curTarget = c->target;
    c->curFov = c->fovDeg;
    c->snapNext = true;
}

void camera_set(Camera *c, Vec3f pos, Vec3f target, float fovDeg) {
    c->pos = pos;
    c->target = target;
    c->fovDeg = fovDeg;
}

void camera_snap(Camera *c) { c->snapNext = true; }

void camera_update(Camera *c, float dt, float stiffness) {
    if (c->snapNext) {
        c->curPos = c->pos;
        c->curTarget = c->target;
        c->curFov = c->fovDeg;
        c->snapNext = false;
        return;
    }
    // Critically-damped-ish exponential approach: k = 1 - e^(-s*dt) ~ s*dt/(1+s*dt)
    float k = stiffness * dt;
    k = k / (1.0f + k);
    c->curPos = v3lerp(c->curPos, c->pos, k);
    c->curTarget = v3lerp(c->curTarget, c->target, k);
    c->curFov = flerp(c->curFov, c->fovDeg, k);
}

void camera_angles(const Camera *c, int *yaw, int *pitch) {
    Vec3f d = v3sub(c->curTarget, c->curPos);
    float h = v3len2d(d);
    *yaw = ang_from_rad(fatan2(d.x, d.z));
    // positive pitch tips +z downward (see mat_rot_yxz)
    *pitch = ang_from_rad(fatan2(-d.y, h));
}
