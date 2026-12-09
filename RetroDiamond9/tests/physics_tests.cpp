// RETRO DIAMOND 9 - physics tests (batted balls, fences, pitches, prediction, contact)
#include "test_framework.h"
#include "gameplay/ball_physics.h"
#include "gameplay/game_state.h"
#include "entities/stadium.h"
#include <string.h>

static Vec3f launch_vel(float mph, float launchDeg, float sprayDeg) {
    float v = mph_to_fps(mph), th = launchDeg * DEG2RAD, ph = sprayDeg * DEG2RAD;
    return v3(v * fcos(th) * fsin(ph), v * fsin(th), v * fcos(th) * fcos(ph));
}

// Fly the ball until it first lands or leaves the park; returns horizontal distance
static float carry(float mph, float launchDeg, float sprayDeg, BallPhys *out) {
    BallPhys b;
    ball_launch(&b, v3(0, 3.0f, 1.5f), launch_vel(mph, launchDeg, sprayDeg));
    for (int i = 0; i < 60 * 12 && !b.landed && !b.overFence && !b.outOfPlay; i++) ball_step(&b, SIM_DT);
    if (out) *out = b;
    Vec3f p = b.landed ? b.firstLand : b.pos;
    return fsqrt(p.x * p.x + p.z * p.z);
}

TEST(physics_unit_conversion) {
    CHECK_NEAR(mph_to_fps(100.0f), 146.667f, 0.01f);
    CHECK_NEAR(fps_to_mph(mph_to_fps(87.3f)), 87.3f, 0.01f);
}

TEST(physics_fly_ball_carry_is_realistic) {
    test_engine_init();
    // Statcast reference: ~100 mph at 28 degrees carries roughly 380-420 ft
    float d = carry(100.0f, 28.0f, 0.0f, 0);
    CHECK_RANGE(d, 360.0f, 440.0f);
    // weak contact stays shallow
    CHECK_RANGE(carry(70.0f, 30.0f, 0.0f, 0), 120.0f, 250.0f);
    // a line drive lands in the outfield
    CHECK_RANGE(carry(95.0f, 14.0f, -10.0f, 0), 180.0f, 300.0f);
    // more exit velocity always carries farther (same angle)
    float last = 0;
    for (int mph = 60; mph <= 110; mph += 10) {
        float c = carry((float)mph, 25.0f, 5.0f, 0);
        CHECK(c > last);
        last = c;
    }
}

TEST(physics_launch_angle_has_an_optimum) {
    test_engine_init();
    float low = carry(98.0f, 10.0f, 0.0f, 0);
    float mid = carry(98.0f, 28.0f, 0.0f, 0);
    float high = carry(98.0f, 60.0f, 0.0f, 0);
    CHECK(mid > low);
    CHECK(mid > high);
}

TEST(physics_no_drag_throw_matches_projectile) {
    BallPhys b;
    Vec3f v = v3(30.0f, 40.0f, 50.0f);
    ball_launch_throw(&b, v3(0, 6.0f, 0), v);
    float t = 0;
    for (int i = 0; i < 60; i++) {   // 1 s, stays airborne
        ball_step(&b, SIM_DT);
        t += SIM_DT;
    }
    CHECK_NEAR(b.pos.x, 30.0f * t, 0.05f);
    CHECK_NEAR(b.pos.z, 50.0f * t, 0.05f);
    CHECK_NEAR(b.pos.y, 6.0f + 40.0f * t - 0.5f * GRAVITY * t * t, 0.6f);
}

TEST(physics_deep_drive_is_a_home_run) {
    test_engine_init();
    BallPhys b;
    carry(108.0f, 29.0f, 0.0f, &b);
    CHECK(b.overFence);
    CHECK_NEAR(b.overFencePhi * RAD2DEG, 0.0f, 3.0f);
    // down the left-field line the fence is shorter
    CHECK(stadium_fence_dist(-45.0f * DEG2RAD) < stadium_fence_dist(0.0f));
    CHECK_NEAR(stadium_fence_dist(0.0f), 404.0f, 1.0f);
    CHECK_NEAR(stadium_fence_dist(45.0f * DEG2RAD), 330.0f, 1.0f);
}

TEST(physics_ground_ball_bounces_and_stops) {
    test_engine_init();
    BallPhys b;
    ball_launch(&b, v3(0, 2.5f, 1.5f), launch_vel(85.0f, -8.0f, 20.0f));
    bool everGround = false;
    int i = 0;
    for (; i < 60 * 40; i++) {
        ball_step(&b, SIM_DT);
        if (b.onGround) everGround = true;
        if (b.onGround && ball_speed(&b) < 0.05f) break;
        if (b.overFence || b.outOfPlay) break;
    }
    CHECK(everGround);
    CHECK(b.bounces >= 1);
    CHECK(i < 60 * 40);                    // came to rest
    CHECK(b.pos.y >= -0.01f);              // never sinks through the field
    float r = fsqrt(b.pos.x * b.pos.x + b.pos.z * b.pos.z);
    CHECK(r < stadium_fence_dist(stadium_spray_angle(b.pos)) + 1.0f);
}

TEST(physics_ball_never_passes_through_fence_low) {
    test_engine_init();
    // low screaming line drives at many angles: either over the wall or stopped inside it
    for (int sp = -44; sp <= 44; sp += 8) {
        BallPhys b;
        ball_launch(&b, v3(0, 3.0f, 1.5f), launch_vel(112.0f, 8.0f, (float)sp));
        for (int i = 0; i < 60 * 30 && !b.overFence && !b.outOfPlay; i++) ball_step(&b, SIM_DT);
        if (b.overFence) continue;
        float r = fsqrt(b.pos.x * b.pos.x + b.pos.z * b.pos.z);
        CHECK(r <= stadium_fence_dist(stadium_spray_angle(b.pos)) + 1.0f);
    }
}

TEST(physics_prediction_matches_simulation) {
    test_engine_init();
    BallPhys b;
    ball_launch(&b, v3(0, 3.0f, 1.5f), launch_vel(92.0f, 22.0f, -18.0f));
    static BallPrediction pr;
    ball_predict(&b, &pr, 10.0f);
    CHECK(pr.n > 10);
    CHECK(pr.landTime > 0.5f);
    int steps = 0;
    float maxErr = 0;
    for (int k = 1; k < pr.n && k < 120; k++) {
        float tk = pr.dt * k;
        while ((steps + 1) * SIM_DT <= tk + 1e-4f) {
            ball_step(&b, SIM_DT);
            steps++;
        }
        float e = v3len(v3sub(b.pos, pr.p[k]));
        if (e > maxErr) maxErr = e;
    }
    CHECK(maxErr < 0.75f);
}

TEST(physics_solve_velocity_hits_target) {
    Vec3f p0 = v3(-1.7f, 6.0f, 54.7f), p1 = v3(0.3f, 2.5f, PLATE_Z);
    Vec3f a = v3(3.0f, -20.0f, 10.0f);
    float T = 0.45f;
    Vec3f v = ball_solve_velocity(p0, p1, T, a);
    Vec3f p = v3add(v3add(p0, v3scale(v, T)), v3scale(a, 0.5f * T * T));
    CHECK_NEAR(p.x, p1.x, 1e-3f);
    CHECK_NEAR(p.y, p1.y, 1e-3f);
    CHECK_NEAR(p.z, p1.z, 1e-3f);
}

TEST(physics_long_throw_reaches_target) {
    test_engine_init();
    Vec3f from = v3(-30.0f, 6.0f, 250.0f), to = v3(0, 4.0f, 0.5f);
    Vec3f v = ball_solve_throw(from, to, mph_to_fps(85.0f));
    BallPhys b;
    ball_launch_throw(&b, from, v);
    float best = 1e9f;
    for (int i = 0; i < 60 * 6; i++) {
        ball_step(&b, SIM_DT);
        float d = v3len(v3sub(b.pos, to));
        if (d < best) best = d;
    }
    CHECK(best < 3.0f);
}

static void make_pitch(Pitch *p, int type, Vec3f target, const PlayerData *pd, float timeScale) {
    memset(p, 0, sizeof(*p));
    Rng r;
    rng_seed(&r, 99);
    pitch_setup(p, type, target, pd, 0.0f, 0.0f, &r, timeScale, 1);
}

TEST(physics_pitches_arrive_on_target_with_correct_timing) {
    const PlayerData *pd = &team_get(0)->pitchers[0];
    Vec3f tgt = v3(0.2f, 2.6f, PLATE_Z);
    Pitch fb, cb, ch;
    make_pitch(&fb, PITCH_FB, tgt, pd, 1.0f);
    make_pitch(&cb, PITCH_CB, tgt, pd, 1.0f);
    make_pitch(&ch, PITCH_CH, tgt, pd, 1.0f);
    // zero location error -> the pitch crosses where it was aimed
    CHECK_NEAR(fb.plate.x, tgt.x, 0.05f);
    CHECK_NEAR(fb.plate.y, tgt.y, 0.05f);
    CHECK_NEAR(cb.plate.y, tgt.y, 0.05f);
    CHECK(fb.strike);
    // a 90-ish mph fastball reaches the plate in ~0.38-0.48 s
    CHECK_RANGE(fb.mph, 84.0f, 100.0f);
    CHECK_RANGE(fb.plateTime, 0.36f, 0.50f);
    // off-speed pitches are slower and take longer
    CHECK(cb.mph < fb.mph - 5.0f);
    CHECK(ch.mph < fb.mph - 5.0f);
    CHECK(cb.plateTime > fb.plateTime);
    CHECK(ch.plateTime > fb.plateTime);
    // the curveball must start higher to drop into the same spot (it breaks down)
    CHECK(cb.vel0.y > fb.vel0.y);
    CHECK(cb.accel.y < fb.accel.y);
    // contact point (in front of the plate) is reached before the plate
    CHECK(fb.contactTime < fb.plateTime);
    CHECK(fb.catchTime > fb.plateTime);
}

TEST(physics_pitch_time_scale_keeps_the_path) {
    const PlayerData *pd = &team_get(1)->pitchers[0];
    Vec3f tgt = v3(-0.4f, 2.0f, PLATE_Z);
    Pitch a, b;
    make_pitch(&a, PITCH_FB, tgt, pd, 1.0f);
    make_pitch(&b, PITCH_FB, tgt, pd, 0.8f);
    CHECK_NEAR(b.plateTime, a.plateTime / 0.8f, 0.01f);
    CHECK_NEAR(b.plate.x, a.plate.x, 0.02f);
    CHECK_NEAR(b.plate.y, a.plate.y, 0.02f);
    Vec3f pa = pitch_pos_at(&a, a.plateTime * 0.5f), pb = pitch_pos_at(&b, b.plateTime * 0.5f);
    CHECK(v3len(v3sub(pa, pb)) < 0.05f);
}

TEST(physics_strike_zone_bounds) {
    CHECK(pitch_in_zone(v3(0, 2.5f, PLATE_Z)));
    CHECK(pitch_in_zone(v3(ZONE_HALF_W - 0.01f, ZONE_BOT + 0.01f, PLATE_Z)));
    CHECK(!pitch_in_zone(v3(0, ZONE_TOP + 0.4f, PLATE_Z)));
    CHECK(!pitch_in_zone(v3(0, ZONE_BOT - 0.4f, PLATE_Z)));
    CHECK(!pitch_in_zone(v3(ZONE_HALF_W + 0.4f, 2.5f, PLATE_Z)));
}

TEST(physics_swing_timing_controls_contact_and_direction) {
    const PlayerData *pd = &team_get(0)->pitchers[0];
    const PlayerData *bat = &team_get(0)->batters[3];
    const DiffParams *dp = diff_params(DIFF_NORMAL);
    Pitch p;
    make_pitch(&p, PITCH_FB, v3(0, 2.6f, PLATE_Z), pd, 1.0f);
    Rng r;
    // perfectly timed swings: almost always contact, average spray near center
    int contact = 0;
    float spraySum = 0;
    for (int i = 0; i < 200; i++) {
        rng_seed(&r, 1000 + i);
        Swing s;
        swing_reset(&s);
        s.started = true;
        s.start = p.contactTime - 0.20f;
        swing_resolve(&s, &p, bat, false, true, BATMODE_TIMING, 0, 0, dp, &r, 1.0f);
        if (s.contact) {
            contact++;
            spraySum += s.sprayDeg;
            CHECK_RANGE(s.exitMph, 20.0f, 125.0f);
        }
    }
    CHECK(contact > 150);
    CHECK_RANGE(spraySum / (contact ? contact : 1), -15.0f, 15.0f);
    // very early swing: whiff
    Swing s;
    swing_reset(&s);
    s.started = true;
    s.start = p.contactTime - 0.20f - 0.30f;
    rng_seed(&r, 5);
    swing_resolve(&s, &p, bat, false, true, BATMODE_TIMING, 0, 0, dp, &r, 1.0f);
    CHECK(!s.contact);
    // slightly early (RHB) pulls the ball to left field (negative spray), late goes the other way
    float early = 0, late = 0;
    int ne = 0, nl = 0;
    for (int i = 0; i < 200; i++) {
        Swing a;
        swing_reset(&a);
        a.started = true;
        a.start = p.contactTime - 0.20f - 0.035f;
        rng_seed(&r, 7000 + i);
        swing_resolve(&a, &p, bat, false, true, BATMODE_TIMING, 0, 0, dp, &r, 1.0f);
        if (a.contact) { early += a.sprayDeg; ne++; }
        Swing b;
        swing_reset(&b);
        b.started = true;
        b.start = p.contactTime - 0.20f + 0.035f;
        rng_seed(&r, 9000 + i);
        swing_resolve(&b, &p, bat, false, true, BATMODE_TIMING, 0, 0, dp, &r, 1.0f);
        if (b.contact) { late += b.sprayDeg; nl++; }
    }
    CHECK(ne > 0 && nl > 0);
    if (ne && nl) CHECK(early / ne < late / nl);
}

TEST(physics_launch_velocity_vector) {
    Swing s;
    swing_reset(&s);
    s.exitMph = 100.0f;
    s.launchDeg = 30.0f;
    s.sprayDeg = 0.0f;
    Vec3f v = swing_launch_velocity(&s);
    CHECK_NEAR(v3len(v), mph_to_fps(100.0f), 0.2f);
    CHECK_NEAR(v.x, 0.0f, 0.01f);
    CHECK(v.y > 0 && v.z > 0);
    CHECK_NEAR(v.y / v.z, 0.5774f, 0.01f);   // tan 30
}
