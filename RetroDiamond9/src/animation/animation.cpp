// RETRO DIAMOND 9 - animation.cpp
#include "animation.h"
#include "../engine/math3d.h"
#include "../generated/anim_data.h"
#include <string.h>

float anim_clip_duration(int clip) {
    if (clip < 0 || clip >= ANIM_CLIP_COUNT) return 1.0f;
    return kAnimClips[clip].durMs * 0.001f;
}
bool anim_clip_loops(int clip) {
    if (clip == ANIM_RUN || clip == ANIM_JOG) return true;
    if (clip < 0 || clip >= ANIM_CLIP_COUNT) return true;
    return kAnimClips[clip].loop != 0;
}
float anim_event_time(int clip) {
    if (clip < 0 || clip >= ANIM_CLIP_COUNT) return 0.0f;
    return kAnimClips[clip].eventMs * 0.001f;
}
const char *anim_clip_name(int clip) {
    if (clip == ANIM_RUN) return "RUN";
    if (clip == ANIM_JOG) return "JOG";
    if (clip < 0 || clip >= ANIM_CLIP_COUNT) return "?";
    return kAnimClips[clip].name;
}

static void key_to_pose(const AnimKeyData *k, Pose *p) {
    for (int j = 0; j < J_COUNT; j++)
        for (int c = 0; c < 3; c++) p->a[j][c] = (float)k->a[j][c];
    p->rootY = k->rootYcm * 0.01f;
}

void pose_lerp(Pose *out, const Pose *a, const Pose *b, float t) {
    for (int j = 0; j < J_COUNT; j++)
        for (int c = 0; c < 3; c++) out->a[j][c] = a->a[j][c] + (b->a[j][c] - a->a[j][c]) * t;
    out->rootY = a->rootY + (b->rootY - a->rootY) * t;
}

void anim_sample(int clip, float t, Pose *out) {
    if (clip < 0 || clip >= ANIM_CLIP_COUNT) clip = ANIM_IDLE;
    const AnimClipData &c = kAnimClips[clip];
    float dur = c.durMs * 0.001f;
    if (c.loop) {
        while (t >= dur) t -= dur;
        if (t < 0) t = 0;
    } else if (t > dur) {
        t = dur;
    }
    int tms = (int)(t * 1000.0f);
    const AnimKeyData *keys = &kAnimKeys[c.firstKey];
    int n = c.nkeys;
    if (n == 1 || tms <= keys[0].tms) { key_to_pose(&keys[0], out); return; }
    for (int i = 0; i + 1 < n; i++) {
        if (tms < keys[i + 1].tms) {
            Pose a, b;
            key_to_pose(&keys[i], &a);
            key_to_pose(&keys[i + 1], &b);
            float span = (float)(keys[i + 1].tms - keys[i].tms);
            float u = (t * 1000.0f - keys[i].tms) / span;
            if (u < 0) u = 0;
            if (u > 1) u = 1;
            u = u * u * (3.0f - 2.0f * u);   // ease in/out
            pose_lerp(out, &a, &b, u);
            return;
        }
    }
    if (c.loop) {
        // wrap from the last key back to the first
        Pose a, b;
        key_to_pose(&keys[n - 1], &a);
        key_to_pose(&keys[0], &b);
        float span = dur * 1000.0f - keys[n - 1].tms;
        float u = span > 0 ? (t * 1000.0f - keys[n - 1].tms) / span : 1.0f;
        if (u > 1) u = 1;
        u = u * u * (3.0f - 2.0f * u);
        pose_lerp(out, &a, &b, u);
        return;
    }
    key_to_pose(&keys[n - 1], out);
}

void pose_run(Pose *p, float phase, float amount) {
    memset(p, 0, sizeof(*p));
    float s = fsin(phase), c = fcos(phase);
    float amp = 20.0f + 30.0f * amount;
    p->a[J_ROOT][0] = 6.0f * amount;
    p->a[J_SPINE][0] = 8.0f + 10.0f * amount;
    p->a[J_SPINE][1] = -8.0f * s * amount;
    p->a[J_NECK][0] = -8.0f * amount;
    // legs: negative pitch = forward
    p->a[J_LHIP][0] = -amp * s - 8.0f * amount;
    p->a[J_RHIP][0] = amp * s - 8.0f * amount;
    float lk = (c > 0 ? c : 0) * (50.0f + 40.0f * amount) + 10.0f;
    float rk = (c < 0 ? -c : 0) * (50.0f + 40.0f * amount) + 10.0f;
    p->a[J_LKNEE][0] = lk;
    p->a[J_RKNEE][0] = rk;
    // arms opposite to legs, elbows bent
    p->a[J_LSHO][0] = amp * 0.9f * s;
    p->a[J_RSHO][0] = -amp * 0.9f * s;
    p->a[J_LSHO][2] = -8.0f;
    p->a[J_RSHO][2] = 8.0f;
    p->a[J_LELB][0] = -70.0f - 15.0f * amount;
    p->a[J_RELB][0] = -70.0f - 15.0f * amount;
    p->a[J_BAT][0] = 0;
    float bob = fabsf_(s);
    p->rootY = -0.12f * amount + 0.18f * amount * bob;
}

void anim_init(Animator *a, int clip) {
    memset(a, 0, sizeof(*a));
    a->clip = clip;
    a->speed = 1.0f;
    a->blend = 1.0f;
    a->blendDur = 0.0f;
    anim_sample(clip == ANIM_RUN || clip == ANIM_JOG ? ANIM_IDLE : clip, 0, &a->current);
    a->from = a->current;
}

void anim_restart(Animator *a, int clip, float blendTime, float speed) {
    a->from = a->current;
    a->clip = clip;
    a->time = 0;
    a->speed = speed;
    a->blend = 0;
    a->blendDur = blendTime;
    if (blendTime <= 0.0f) a->blend = 1.0f;
}

void anim_play(Animator *a, int clip, float blendTime, float speed) {
    if (a->clip == clip) {
        a->speed = speed;
        return;
    }
    anim_restart(a, clip, blendTime, speed);
}

bool anim_finished(const Animator *a) {
    if (anim_clip_loops(a->clip)) return false;
    return a->time >= anim_clip_duration(a->clip);
}

void anim_update(Animator *a, float dt, float moveSpeed) {
    a->time += dt * a->speed;
    Pose target;
    if (a->clip == ANIM_RUN || a->clip == ANIM_JOG) {
        // stride frequency follows ground speed (about 2.6 strides/s at 25 ft/s)
        float sp = moveSpeed < 3.0f ? 3.0f : moveSpeed;
        a->runPhase += dt * (4.0f + sp * 0.38f) * 2.0f;
        if (a->runPhase > 2.0f * PI_F) a->runPhase -= 2.0f * PI_F;
        float amt = a->clip == ANIM_JOG ? 0.35f : fclamp(sp / 26.0f, 0.4f, 1.0f);
        a->runAmount = amt;
        pose_run(&target, a->runPhase, amt);
    } else {
        anim_sample(a->clip, a->time, &target);
    }
    if (a->blend < a->blendDur) {
        a->blend += dt;
        float u = a->blendDur > 0 ? a->blend / a->blendDur : 1.0f;
        if (u > 1) u = 1;
        pose_lerp(&a->current, &a->from, &target, u);
    } else {
        a->current = target;
    }
}
