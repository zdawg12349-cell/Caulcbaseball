// RETRO DIAMOND 9 - ball_physics.h
// Baseball flight: gravity, quadratic air drag, pitch break (constant extra
// acceleration), ground bounces, rolling friction, outfield-fence collisions
// and home-run detection. Deterministic, so fielders can predict the path by
// running the same integrator ahead of time.
#ifndef RD9_BALL_PHYSICS_H
#define RD9_BALL_PHYSICS_H

#include "../engine/math3d.h"

#define BALL_RADIUS 0.12f
#define GRAVITY 32.17f
#define SIM_DT (1.0f / 60.0f)

enum BallMode {
    BM_HELD = 0,     // carried by a player (position set externally)
    BM_PITCH,        // pitched: constant acceleration (gravity + break), no drag/bounce until past plate
    BM_FREE,         // batted / thrown / loose: full physics
    BM_DEAD,         // out of play, frozen
};

struct BallPhys {
    Vec3f pos, vel;
    Vec3f accel;         // extra acceleration for pitches (break), includes gravity in BM_PITCH
    int mode;
    bool onGround;       // rolling
    int bounces;
    bool hitFence;
    bool overFence;      // left the field over the fence (fair or foul)
    float overFencePhi;  // spray angle where it crossed
    float time;          // time since launch
    float firstLandTime;
    Vec3f firstLand;     // first ground contact point
    bool landed;
    float drag;          // drag multiplier (1 = batted ball, 0 = throws follow exact arcs)
    bool outOfPlay;      // cleared a foul-territory wall / went into the stands
    bool hitWall;        // bounced off a foul-territory wall or the backstop
};

void ball_reset(BallPhys *b, Vec3f pos);
void ball_launch(BallPhys *b, Vec3f pos, Vec3f vel);                 // free flight (with drag)
void ball_launch_throw(BallPhys *b, Vec3f pos, Vec3f vel);           // free flight, no drag
void ball_launch_pitch(BallPhys *b, Vec3f pos, Vec3f vel, Vec3f accel);
void ball_step(BallPhys *b, float dt);
float ball_speed(const BallPhys *b);

// Prediction of a free ball (from its current state)
#define PRED_MAX 360
struct BallPrediction {
    int n;
    float dt;                 // time between samples
    Vec3f p[PRED_MAX];
    bool ground[PRED_MAX];    // on the ground (rolling or bouncing near 0)
    float landTime;           // first bounce time (or -1 if it never lands in the field)
    Vec3f landPos;
    bool homeRun;
    float stopTime;
};
void ball_predict(const BallPhys *b, BallPrediction *out, float maxTime);

// Velocity needed to go from p0 to p1 in time T under acceleration a (no drag)
Vec3f ball_solve_velocity(Vec3f p0, Vec3f p1, float T, Vec3f a);
// Same but accounts for drag with a short correction loop (used for long throws)
Vec3f ball_solve_throw(Vec3f p0, Vec3f p1, float speed);

float mph_to_fps(float mph);
float fps_to_mph(float fps);

#endif
