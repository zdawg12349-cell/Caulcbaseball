// RETRO DIAMOND 9 - player.cpp
#include "player.h"
#include "../engine/renderer.h"
#include "../generated/model_data.h"
#include <string.h>

// Which animation joint drives each model joint (-1 = rigid attachment)
static const int kJointAnim[MJ_COUNT] = {J_ROOT, J_SPINE, J_NECK, J_LSHO, J_LELB, J_RSHO, J_RELB,
                                         J_LHIP, J_LKNEE, J_RHIP, J_RKNEE, J_BAT, -1, -1};

enum PartCond { PC_ALWAYS = 0, PC_CAP, PC_HELMET, PC_FLAP, PC_CATCHER, PC_GLOVE, PC_BAREHAND, PC_BAT };
static uint8_t s_partCond[MODEL_PART_COUNT];
static Vec3x s_partCenter[MODEL_PART_COUNT];
static fx s_partHalf[MODEL_PART_COUNT][3];
static Vec3x s_jointOff[MJ_COUNT];
static uint8_t s_jointOrder[MJ_COUNT];   // evaluation order: every parent before its children
static bool s_modelReady = false;

static const uint16_t kSkin[4] = {0, 0, 0, 0};

uint16_t uniform_skin(int index) {
    static const uint8_t tones[4][3] = {{236, 196, 160}, {206, 156, 116}, {160, 110, 76}, {108, 72, 50}};
    index &= 3;
    return rgb565(tones[index][0], tones[index][1], tones[index][2]);
}

void player_model_init(void) {
    (void)kSkin;
    for (int i = 0; i < MODEL_PART_COUNT; i++) {
        const ModelPartData &p = kModelParts[i];
        uint8_t c = PC_ALWAYS;
        if (!strcmp(p.name, "cap") || !strcmp(p.name, "brim")) c = PC_CAP;
        else if (!strcmp(p.name, "helmet")) c = PC_HELMET;
        else if (!strcmp(p.name, "flap")) c = PC_FLAP;
        else if (!strcmp(p.name, "mask") || !strcmp(p.name, "chestpad")) c = PC_CATCHER;
        else if (!strcmp(p.name, "glove")) c = PC_GLOVE;
        else if (!strcmp(p.name, "handL")) c = PC_BAREHAND;
        else if (!strcmp(p.name, "bat")) c = PC_BAT;
        s_partCond[i] = c;
        s_partCenter[i] = v3x(fx_from_float(p.cx), fx_from_float(p.cy), fx_from_float(p.cz));
        s_partHalf[i][0] = fx_from_float(p.hx);
        s_partHalf[i][1] = fx_from_float(p.hy);
        s_partHalf[i][2] = fx_from_float(p.hz);
    }
    for (int j = 0; j < MJ_COUNT; j++)
        s_jointOff[j] = v3x(fx_from_float(kModelJoints[j].ox), fx_from_float(kModelJoints[j].oy), fx_from_float(kModelJoints[j].oz));
    // The joint table follows the animation joint order, so a joint can come before
    // its parent (the bat, held by the right hand). Evaluate parents first.
    bool done[MJ_COUNT] = {};
    int n = 0;
    while (n < MJ_COUNT) {
        int before = n;
        for (int j = 0; j < MJ_COUNT; j++) {
            int parent = kModelJoints[j].parent;
            if (!done[j] && (parent < 0 || done[parent])) {
                done[j] = true;
                s_jointOrder[n++] = (uint8_t)j;
            }
        }
        if (n == before) break;   // a cycle: cannot happen with the converter's checks
    }
    s_modelReady = true;
}

void player_init(PlayerEntity *p, Vec3f pos, float heading, const Uniform *u, uint8_t gear, bool mirror, int clip) {
    if (!s_modelReady) player_model_init();
    memset(p, 0, sizeof(*p));
    p->pos = pos;
    p->heading = heading;
    p->uni = *u;
    p->gear = gear;
    p->mirror = mirror;
    p->visible = true;
    anim_init(&p->anim, clip);
    anim_update(&p->anim, 0.0f, 0.0f);
    player_update_skeleton(p);
}

// Joint matrices for the current pose (model root at origin + yaw/mirror applied)
static void compute_joints(const PlayerEntity *p, Mat34 *J, const Mat34 *root) {
    const Pose &ps = p->anim.current;
    for (int k = 0; k < MJ_COUNT; k++) {
        const int j = s_jointOrder[k];
        Mat34 local;
        int a = kJointAnim[j];
        if (a >= 0) mat_rot_yxz(&local, ang_from_deg(ps.a[a][1]), ang_from_deg(ps.a[a][0]), ang_from_deg(ps.a[a][2]));
        else mat_identity(&local);
        local.t = s_jointOff[j];
        int parent = kModelJoints[j].parent;
        if (parent < 0) mat_mul(&J[j], root, &local);
        else mat_mul(&J[j], &J[parent], &local);
    }
}

static Vec3f to_f(Vec3x v) { return v3(fx_to_float(v.x), fx_to_float(v.y), fx_to_float(v.z)); }

static Mat34 s_lastJ[MJ_COUNT];   // scratch
typedef char rd9_joint_count_check[(MJ_COUNT == 14) ? 1 : -1];

static void build_root(const PlayerEntity *p, Mat34 *root, float yOffset) {
    mat_rot_yxz(root, ang_from_rad(p->heading), 0, 0);
    if (p->mirror) {
        for (int i = 0; i < 3; i++) root->m[i][0] = -root->m[i][0];
    }
    root->t = v3x_from(v3(p->pos.x, p->pos.y + yOffset, p->pos.z));
}

void player_update_skeleton(PlayerEntity *p) {
    // 1) ground the feet: evaluate with root at origin
    Mat34 root;
    build_root(p, &root, 0);
    root.t = v3x(0, 0, 0);
    compute_joints(p, s_lastJ, &root);
    Vec3x sole = v3x(0, fx_from_float(-1.41f), fx_from_float(0.12f));
    Vec3x toe = v3x(0, fx_from_float(-1.41f), fx_from_float(0.40f));
    fx minY = 0x7FFFFFFF;
    const int knees[2] = {MJ_LKNEE, MJ_RKNEE};
    for (int k = 0; k < 2; k++) {
        Vec3x a = mat_apply(&s_lastJ[knees[k]], sole);
        Vec3x b = mat_apply(&s_lastJ[knees[k]], toe);
        if (a.y < minY) minY = a.y;
        if (b.y < minY) minY = b.y;
    }
    float lift = p->anim.current.rootY > 0 ? p->anim.current.rootY : 0.0f;
    p->liftY = lift;
    float yOff = -fx_to_float(minY) + lift;
    // 2) world joints. mat_mul() adds translations exactly, so moving the root
    //    only shifts every joint by the root translation: no second pass needed.
    Vec3x T = v3x_from(v3(p->pos.x, p->pos.y + yOff, p->pos.z));
    for (int j = 0; j < MJ_COUNT; j++) {
        s_lastJ[j].t.x += T.x;
        s_lastJ[j].t.y += T.y;
        s_lastJ[j].t.z += T.z;
    }
    memcpy(p->J, s_lastJ, sizeof(p->J));
    p->handR = to_f(mat_apply(&s_lastJ[MJ_RHAND], v3x(0, fx_from_float(-0.08f), 0)));
    p->handL = to_f(mat_apply(&s_lastJ[MJ_LHAND], v3x(0, fx_from_float(-0.12f), fx_from_float(0.12f))));
    p->batKnob = to_f(mat_apply(&s_lastJ[MJ_BAT], v3x(0, 0, 0)));
    p->batTip = to_f(mat_apply(&s_lastJ[MJ_BAT], v3x(0, fx_from_float(2.65f), 0)));
    p->head = to_f(mat_apply(&s_lastJ[MJ_NECK], v3x(0, fx_from_float(0.4f), 0)));
}

void player_update(PlayerEntity *p, float dt) {
    anim_update(&p->anim, dt, p->moveSpeed);
    player_update_skeleton(p);
}

static uint16_t material_color(const PlayerEntity *p, int mat) {
    switch (mat) {
    case MM_JERSEY: return p->uni.jersey;
    case MM_PANTS: return p->uni.pants;
    case MM_CAP: return p->uni.cap;
    case MM_ACCENT: return p->uni.accent;
    case MM_SKIN: return p->uni.skin;
    case MM_SHOE: return rgb565(28, 28, 32);
    case MM_GLOVE: return rgb565(132, 78, 36);
    case MM_BAT: return rgb565(218, 174, 112);
    case MM_HELMET: return p->uni.helmet;
    case MM_GEAR: return rgb565(44, 44, 52);
    default: return rgb565(50, 36, 26);
    }
}

void player_draw(const PlayerEntity *p, int lodBias) {
    if (!p->visible) return;
    Vec3f mid = v3add(p->pos, v3(0, 3.0f, 0));
    if (!r_sphere_visible(mid, 4.5f)) return;
    // choose LOD by projected height
    float ppf = r_pixels_per_foot(mid);
    float h = ppf * 6.0f;
    int lodBit;
    float t0 = 46.0f, t1 = 16.0f;
    if (lodBias > 0) { t0 = 80.0f; t1 = 26.0f; }
    if (lodBias < 0) { t0 = 30.0f; t1 = 10.0f; }
    if (h > t0) lodBit = 1;
    else if (h > t1) lodBit = 2;
    else lodBit = 4;

    const Mat34 *J = p->J;
    const bool helmet = (p->gear & (GEAR_HELMET | GEAR_CATCHER)) != 0;
    for (int i = 0; i < MODEL_PART_COUNT; i++) {
        const ModelPartData &pd = kModelParts[i];
        if (!(pd.lodMask & lodBit)) continue;
        switch (s_partCond[i]) {
        case PC_CAP: if (helmet || !(p->gear & GEAR_CAP)) continue; break;
        case PC_HELMET: if (!helmet) continue; break;
        case PC_FLAP: if (!(p->gear & GEAR_HELMET)) continue; break;
        case PC_CATCHER: if (!(p->gear & (GEAR_CATCHER | GEAR_UMPIRE))) continue; break;
        case PC_GLOVE: if (!(p->gear & GEAR_GLOVE)) continue; break;
        case PC_BAREHAND: if (p->gear & GEAR_GLOVE) continue; break;
        case PC_BAT: if (!(p->gear & GEAR_BAT)) continue; break;
        default: break;
        }
        Mat34 m = J[pd.joint];
        m.t = mat_apply(&J[pd.joint], s_partCenter[i]);
        r_draw_box(&m, s_partHalf[i][0], s_partHalf[i][1], s_partHalf[i][2], material_color(p, pd.mat), 0);
    }
}

void player_draw_shadow(const PlayerEntity *p) {
    if (!p->visible) return;
    Vec3x pts[8];
    float sun_dx = 0.6f, sun_dz = 0.7f;   // shadow offset away from the sun
    float scale = 1.0f / (1.0f + p->liftY * 0.4f);
    for (int i = 0; i < 8; i++) {
        float a = i * (2.0f * PI_F / 8.0f);
        pts[i] = v3x_from(v3(p->pos.x + sun_dx + 1.5f * scale * fsin(a), 0.02f, p->pos.z + sun_dz + 1.1f * scale * fcos(a)));
    }
    r_draw_poly(pts, 8, 0, PF_SHADOW);
}
