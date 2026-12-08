// RETRO DIAMOND 9 - pitching.cpp
// Pitch types, velocity, movement (constant break acceleration), location
// error from control/fatigue/meter, and the exact flight equations used by
// both the batter AI and the renderer.
#include "game_state.h"

static const char *kPitchNames[PITCH_TYPES] = {"FASTBALL", "CURVEBALL", "CHANGEUP"};
static const char *kPitchShort[PITCH_TYPES] = {"FB", "CB", "CH"};

const char *pitch_name(int t) { return (t >= 0 && t < PITCH_TYPES) ? kPitchNames[t] : "?"; }
const char *pitch_short(int t) { return (t >= 0 && t < PITCH_TYPES) ? kPitchShort[t] : "?"; }

float pitch_fatigue(const PlayerData *pd, int pitches) {
    float maxP = 45.0f + pd->stamina * 0.75f;
    float f = ((float)pitches - 0.65f * maxP) / (0.45f * maxP);
    return fclamp(f, 0.0f, 1.2f);
}

float pitch_type_speed(const PlayerData *pd, int type, float fatigue) {
    float fb = 83.0f + pd->velocity * 0.15f - 3.0f * fatigue;
    switch (type) {
    case PITCH_CB: return fb * 0.81f;
    case PITCH_CH: return fb * 0.86f;
    default: return fb;
    }
}

bool pitch_in_zone(Vec3f p) {
    return p.x >= -ZONE_HALF_W && p.x <= ZONE_HALF_W && p.y >= ZONE_BOT && p.y <= ZONE_TOP;
}

Vec3f pitch_pos_at(const Pitch *p, float t) {
    return v3(p->release.x + p->vel0.x * t + 0.5f * p->accel.x * t * t,
              p->release.y + p->vel0.y * t + 0.5f * p->accel.y * t * t,
              p->release.z + p->vel0.z * t + 0.5f * p->accel.z * t * t);
}

// time for the pitch to reach plane z = zp (vz < 0, az >= 0)
static float time_to_z(const Pitch *p, float zp) {
    float vz = p->vel0.z, az = p->accel.z, dz = p->release.z - zp;
    if (az < 0.001f) return dz / -vz;
    float disc = vz * vz - 2.0f * az * dz;
    if (disc < 0.0f) disc = 0.0f;
    return (-vz - fsqrt(disc)) / az;
}

void pitch_setup(Pitch *p, int type, Vec3f target, const PlayerData *pd, float fatigue, float extraError, Rng *rng,
                 float timeScale, int hand) {
    p->type = type;
    float mph = pitch_type_speed(pd, type, fatigue) + rng_signed(rng) * 0.8f;
    p->mph = mph;
    float speed = mph_to_fps(mph);
    float mv = 0.7f + 0.6f * pd->movement / 99.0f;
    float ax = 0, ay = 0;
    switch (type) {
    case PITCH_FB: ay = 11.0f; ax = -hand * 4.0f * mv; break;
    case PITCH_CB: ay = -13.0f * mv; ax = hand * 7.0f * mv; break;
    case PITCH_CH: ay = 4.0f; ax = -hand * 7.0f * mv; break;
    }
    // location error: control, fatigue, meter (user) or difficulty (CPU)
    float sigma = (0.70f - pd->control * 0.0040f) * (1.0f + 0.9f * fatigue) * extraError;
    if (type == PITCH_CB) sigma *= 1.15f;
    Vec3f aimPt = target;
    aimPt.x += rng_gauss(rng) * sigma;
    aimPt.y += rng_gauss(rng) * sigma;
    aimPt.z = PLATE_Z;
    p->target = target;
    // release point (arm side), slightly varied
    if (!(p->release.y > 4.0f && p->release.y < 8.0f && p->release.z > 50.0f && p->release.z < 59.0f))
        p->release = v3(-1.7f * hand, 6.0f, 54.7f);
    float dist = p->release.z - PLATE_Z;
    float az = 0.0013f * speed * speed;   // air drag slows the pitch ~8% by the plate
    float T = dist / (speed * 0.955f);
    Vec3f acc = v3(ax, ay - GRAVITY, az);
    Vec3f v0 = ball_solve_velocity(p->release, aimPt, T, acc);
    // time scaling (same trajectory, slower): v*s, a*s^2
    float s = timeScale;
    p->vel0 = v3scale(v0, s);
    p->accel = v3scale(acc, s * s);
    p->plateTime = time_to_z(p, PLATE_Z);
    p->contactTime = time_to_z(p, CONTACT_Z);
    p->catchTime = time_to_z(p, CATCHER_Z + 0.6f);
    p->plate = pitch_pos_at(p, p->plateTime);
    p->strike = pitch_in_zone(p->plate);
}
