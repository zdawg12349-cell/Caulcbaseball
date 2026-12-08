// RETRO DIAMOND 9 - player.h
// Visual player entity: articulated low-poly model (rigid boxes on a joint
// hierarchy, see assets/models/player.model) driven by an Animator.
#ifndef RD9_PLAYER_H
#define RD9_PLAYER_H

#include "../engine/math3d.h"
#include "../animation/animation.h"
#include <stdint.h>

enum Gear {
    GEAR_CAP = 1,       // ball cap (otherwise batting helmet)
    GEAR_GLOVE = 2,
    GEAR_BAT = 4,
    GEAR_CATCHER = 8,   // mask + chest protector
    GEAR_HELMET = 16,
    GEAR_UMPIRE = 32,
};

struct Uniform {
    uint16_t jersey, pants, cap, accent, skin, helmet;
};

struct PlayerEntity {
    Vec3f pos;          // feet position on the ground
    float heading;      // radians, 0 = facing +z, positive turns toward +x
    Animator anim;
    Uniform uni;
    uint8_t gear;
    bool mirror;        // left-handed (bat/throw) -> model mirrored
    bool visible;
    float moveSpeed;    // current ground speed (drives run cycle)
    float liftY;        // extra height (jumps), computed
    // world-space positions computed by player_update_skeleton()
    Vec3f handR, handL, batTip, batKnob, head;
    Mat34 J[14];        // world joint matrices (cached for drawing)
};

void player_model_init(void);
void player_init(PlayerEntity *p, Vec3f pos, float heading, const Uniform *u, uint8_t gear, bool mirror, int clip);
void player_update(PlayerEntity *p, float dt);          // animation + skeleton
void player_update_skeleton(PlayerEntity *p);
void player_draw(const PlayerEntity *p, int lodBias);   // lodBias: quality-dependent
void player_draw_shadow(const PlayerEntity *p);
uint16_t uniform_skin(int index);

#endif
