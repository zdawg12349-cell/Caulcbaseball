// RETRO DIAMOND 9 - animation.h
// Lightweight articulated (rigid-part skeletal) animation:
//  * 12 joints + root height, Euler angles in degrees
//  * keyframe clips (converted from assets/animations/*.anim by tools/asset_converter.py)
//  * procedural run/jog cycle and idle breathing
//  * cross-fade blending between clips
#ifndef RD9_ANIMATION_H
#define RD9_ANIMATION_H

#include <stdint.h>

enum Joint {
    J_ROOT = 0,   // pelvis orientation
    J_SPINE,
    J_NECK,
    J_LSHO,
    J_LELB,
    J_RSHO,
    J_RELB,
    J_LHIP,
    J_LKNEE,
    J_RHIP,
    J_RKNEE,
    J_BAT,        // bat relative to the right hand
    J_COUNT
};

struct Pose {
    float a[J_COUNT][3];   // pitch, yaw, roll (degrees)
    float rootY;           // pelvis height offset (feet)
};

// Clip ids (order must match the generated table; see assets/animations/clips.anim)
enum AnimClip {
    ANIM_IDLE = 0,
    ANIM_READY,
    ANIM_BAT_STANCE,
    ANIM_BAT_SWING,
    ANIM_BAT_CHECK,
    ANIM_PITCH,
    ANIM_THROW,
    ANIM_CATCH_HIGH,
    ANIM_FIELD_LOW,
    ANIM_CELEBRATE,
    ANIM_CATCHER,
    ANIM_CATCHER_THROW,
    ANIM_UMPIRE,
    ANIM_UMP_STRIKE,
    ANIM_LEADOFF,
    ANIM_SLIDE,
    ANIM_DEJECTED,
    ANIM_CLIP_COUNT,
    // procedural
    ANIM_RUN = 100,
    ANIM_JOG = 101,
};

// Key timing constants used by gameplay (seconds into the clip)
float anim_clip_duration(int clip);
bool anim_clip_loops(int clip);
float anim_event_time(int clip);   // release (pitch/throw) or contact (swing) moment
const char *anim_clip_name(int clip);

struct Animator {
    int clip;
    float time;
    float speed;          // playback rate
    float runPhase;
    float runAmount;      // 0..1 (stride amplitude)
    Pose from;            // pose at start of a cross-fade
    float blend, blendDur;
    Pose current;
};

void anim_init(Animator *a, int clip);
void anim_play(Animator *a, int clip, float blendTime, float speed = 1.0f);   // restarts if different clip
void anim_restart(Animator *a, int clip, float blendTime, float speed = 1.0f); // always restarts
void anim_update(Animator *a, float dt, float moveSpeed);  // moveSpeed (ft/s) drives the run cycle
bool anim_finished(const Animator *a);
void anim_sample(int clip, float t, Pose *out);
void pose_lerp(Pose *out, const Pose *a, const Pose *b, float t);
void pose_run(Pose *out, float phase, float amount);

#endif
