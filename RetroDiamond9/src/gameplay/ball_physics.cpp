// RETRO DIAMOND 9 - ball_physics.cpp
#include "ball_physics.h"
#include "../entities/stadium.h"
#include <string.h>

static const float kDrag = 0.00125f;      // 1/ft  (a = -k |v| v)
static const float kBounceGrass = 0.46f;
static const float kBounceDirt = 0.40f;
static const float kRollGrass = 15.0f;    // ft/s^2
static const float kRollDirt = 17.0f;

float mph_to_fps(float mph) { return mph * 1.46667f; }
float fps_to_mph(float fps) { return fps * 0.681818f; }

void ball_reset(BallPhys *b, Vec3f pos) {
    memset(b, 0, sizeof(*b));
    b->pos = pos;
    b->mode = BM_HELD;
    b->firstLandTime = -1;
    b->outOfPlay = false;
    b->hitWall = false;
}

void ball_launch(BallPhys *b, Vec3f pos, Vec3f vel) {
    ball_reset(b, pos);
    b->vel = vel;
    b->mode = BM_FREE;
    b->drag = 1.0f;
}

void ball_launch_throw(BallPhys *b, Vec3f pos, Vec3f vel) {
    ball_launch(b, pos, vel);
    b->drag = 0.0f;
}

void ball_launch_pitch(BallPhys *b, Vec3f pos, Vec3f vel, Vec3f accel) {
    ball_reset(b, pos);
    b->vel = vel;
    b->accel = accel;
    b->mode = BM_PITCH;
}

float ball_speed(const BallPhys *b) { return v3len(b->vel); }

static bool on_dirt(Vec3f p) {
    // infield skin: within 95 ft of the rubber and fair-ish, minus the infield grass diamond
    float dz = p.z - MOUND_Z;
    if (p.x * p.x + dz * dz > 95.0f * 95.0f) {
        // warning track
        float r = fsqrt(p.x * p.x + p.z * p.z);
        return r > stadium_fence_dist(stadium_spray_angle(p)) - 14.0f;
    }
    float ax = p.x < 0 ? -p.x : p.x;
    float dd = ax + (p.z - 63.64f < 0 ? 63.64f - p.z : p.z - 63.64f);
    return dd > 59.4f;   // outside the grass diamond
}

void ball_step(BallPhys *b, float dt) {
    if (b->mode == BM_HELD || b->mode == BM_DEAD) return;
    b->time += dt;
    if (b->mode == BM_PITCH) {
        b->vel = v3add(b->vel, v3scale(b->accel, dt));
        b->pos = v3add(b->pos, v3scale(b->vel, dt));
        if (b->pos.y < BALL_RADIUS) {   // pitch in the dirt: becomes a free ball
            b->pos.y = BALL_RADIUS;
            b->vel.y = -b->vel.y * kBounceDirt;
            b->mode = BM_FREE;
        }
        return;
    }
    Vec3f prev = b->pos;
    if (!b->onGround) {
        float sp = v3len(b->vel) * b->drag;
        Vec3f a = v3(-kDrag * sp * b->vel.x, -GRAVITY - kDrag * sp * b->vel.y, -kDrag * sp * b->vel.z);
        b->vel = v3add(b->vel, v3scale(a, dt));
        b->pos = v3add(b->pos, v3scale(b->vel, dt));
        float gy = (!b->overFence) ? stadium_ground_height(b->pos) : 0.0f;
        if (b->pos.y < gy + BALL_RADIUS && b->vel.y < 0) {
            if (!b->landed) {
                b->landed = true;
                b->firstLand = b->pos;
                b->firstLandTime = b->time;
            }
            b->bounces++;
            bool dirt = on_dirt(b->pos);
            b->pos.y = gy + BALL_RADIUS;
            b->vel.y = -b->vel.y * (dirt ? kBounceDirt : kBounceGrass);
            b->vel.x *= 0.78f;
            b->vel.z *= 0.78f;
            if (b->vel.y < 3.0f) {
                b->vel.y = 0;
                b->onGround = true;
            }
        }
    } else {
        // rolling
        float sp = v3len2d(b->vel);
        float dec = (on_dirt(b->pos) ? kRollDirt : kRollGrass) + 0.12f * sp;
        if (sp <= dec * dt) {
            b->vel = v3(0, 0, 0);
        } else {
            float k = (sp - dec * dt) / sp;
            b->vel.x *= k;
            b->vel.z *= k;
        }
        b->pos = v3add(b->pos, v3scale(b->vel, dt));
        b->pos.y = stadium_ground_height(b->pos) + BALL_RADIUS;
    }

    // Outfield fence (fair territory between the poles, plus its extension a little into foul ground)
    if (!b->overFence) {
        float r = v3len2d(b->pos);
        float phi = stadium_spray_angle(b->pos);
        if (b->pos.z > 0 && phi > -50.0f * DEG2RAD && phi < 50.0f * DEG2RAD) {
            float R = stadium_fence_dist(phi);
            if (r >= R) {
                float prevR = v3len2d(prev);
                if (b->pos.y > FENCE_HEIGHT + BALL_RADIUS && prevR < R + 2.0f) {
                    b->overFence = true;
                    b->overFencePhi = phi;
                } else if (b->pos.y <= FENCE_HEIGHT + BALL_RADIUS) {
                    // bounce off the wall
                    Vec3f n = v3(-b->pos.x / r, 0, -b->pos.z / r);   // inward normal
                    float vn = v3dot(b->vel, n);
                    if (vn < 0) {
                        b->vel = v3sub(b->vel, v3scale(n, (1.0f + 0.35f) * vn));
                        b->vel.x *= 0.7f;
                        b->vel.z *= 0.7f;
                    }
                    float s = (R - 0.5f) / r;
                    b->pos.x *= s;
                    b->pos.z *= s;
                    b->hitFence = true;
                }
            }
        }
        // foul-territory walls and backstop (6.5 ft high): bounce below, out of play above
        if (!b->outOfPlay && !b->overFence && !stadium_in_play_area(b->pos) && stadium_in_play_area(prev)) {
            Vec3f p = b->pos;
            float ax = p.x < 0 ? -p.x : p.x;
            bool foulSide = p.z < ax;
            if (foulSide) {
                if (p.y < 6.5f) {
                    Vec3f n;
                    float r = v3len2d(p);
                    if ((p.z < 0 && ax <= 42.43f) || r > 330.0f) n = v3(-p.x / r, 0, -p.z / r);
                    else n = p.x > 0 ? v3(-0.7071f, 0, 0.7071f) : v3(0.7071f, 0, 0.7071f);
                    float vn = v3dot(b->vel, n);
                    if (vn < 0) {
                        b->vel = v3sub(b->vel, v3scale(n, 1.3f * vn));
                        b->vel.x *= 0.6f;
                        b->vel.z *= 0.6f;
                    }
                    b->pos.x = prev.x;
                    b->pos.z = prev.z;
                    b->hitWall = true;
                } else {
                    b->outOfPlay = true;
                }
            }
        }
    } else {
        // in the stands: stop once it drops into the seats
        float r = v3len2d(b->pos);
        float phi = stadium_spray_angle(b->pos);
        float R = stadium_fence_dist(phi);
        float seatH = FENCE_HEIGHT + (r - R) * 0.56f;
        if (b->pos.y < seatH || b->pos.y < 0) {
            b->mode = BM_DEAD;
            b->vel = v3(0, 0, 0);
        }
    }
}

void ball_predict(const BallPhys *b, BallPrediction *out, float maxTime) {
    BallPhys sim = *b;
    if (sim.mode == BM_HELD || sim.mode == BM_DEAD) sim.mode = BM_DEAD;
    out->dt = 2.0f * SIM_DT;
    out->landTime = -1;
    out->homeRun = false;
    out->stopTime = -1;
    int n = 0;
    float t = 0;
    bool landed = sim.landed;
    while (n < PRED_MAX && t <= maxTime) {
        out->p[n] = sim.pos;
        out->ground[n] = sim.onGround || sim.pos.y < 0.6f;
        n++;
        for (int k = 0; k < 2; k++) ball_step(&sim, SIM_DT);
        t += out->dt;
        if (!landed && sim.landed) {
            landed = true;
            out->landTime = t;
            out->landPos = sim.firstLand;
        }
        if (sim.overFence) out->homeRun = true;
        if (sim.mode == BM_DEAD) break;
        if (sim.onGround && sim.vel.x == 0 && sim.vel.z == 0) {
            out->stopTime = t;
            // keep a few samples of the resting ball
            for (int k = 0; k < 4 && n < PRED_MAX; k++) {
                out->p[n] = sim.pos;
                out->ground[n] = true;
                n++;
            }
            break;
        }
    }
    if (b->landed) {
        out->landTime = 0;
        out->landPos = b->firstLand;
    }
    out->n = n;
}

Vec3f ball_solve_velocity(Vec3f p0, Vec3f p1, float T, Vec3f a) {
    if (T < 0.05f) T = 0.05f;
    Vec3f d = v3sub(p1, p0);
    return v3(d.x / T - 0.5f * a.x * T, d.y / T - 0.5f * a.y * T, d.z / T - 0.5f * a.z * T);
}

Vec3f ball_solve_throw(Vec3f p0, Vec3f p1, float speed) {
    float dist = v3len(v3sub(p1, p0));
    float T = dist / (speed < 20 ? 20 : speed);
    return ball_solve_velocity(p0, p1, T, v3(0, -GRAVITY, 0));
}
