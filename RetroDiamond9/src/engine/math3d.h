// RETRO DIAMOND 9 - math3d.h
// Fixed-point (16.16) math for the renderer, plus small float helpers for
// gameplay. The TI-Nspire CX II CPU (ARM926EJ-S) has no FPU, so everything
// that runs per-vertex or per-pixel uses integer math. Gameplay code (a few
// dozen objects) uses float, with table-based trig to avoid slow libm calls.
#ifndef RD9_MATH3D_H
#define RD9_MATH3D_H

#include <stdint.h>

typedef int32_t fx;              // 16.16 fixed point
#define FX_SHIFT 16
#define FX_ONE   (1 << FX_SHIFT)
#define FX_HALF  (1 << (FX_SHIFT - 1))

static inline fx fx_from_int(int v) { return (fx)(v << FX_SHIFT); }
static inline fx fx_from_float(float f) { return (fx)(f * 65536.0f); }
static inline float fx_to_float(fx v) { return (float)v * (1.0f / 65536.0f); }
static inline int fx_to_int(fx v) { return v >> FX_SHIFT; }
static inline fx fx_mul(fx a, fx b) { return (fx)(((int64_t)a * b) >> FX_SHIFT); }
static inline fx fx_div(fx a, fx b) { return (fx)(((int64_t)a << FX_SHIFT) / b); }

// ---- Angles: 4096 units per full turn -------------------------------------
#define ANG_FULL 4096
#define ANG_MASK 4095
#define ANG_QUARTER 1024
#define ANG_HALF 2048

// sin/cos table, Q14 (16384 == 1.0)
extern int16_t g_sinTable[ANG_FULL];
void math_init(void);

static inline int32_t isin(int a) { return g_sinTable[a & ANG_MASK]; }           // Q14
static inline int32_t icos(int a) { return g_sinTable[(a + ANG_QUARTER) & ANG_MASK]; }

int ang_from_deg(float deg);
int ang_from_rad(float rad);

// Table-driven float trig (good to ~0.1 degree, much faster than libm on soft-float).
float fsin(float rad);
float fcos(float rad);
float fatan2(float y, float x);
float fsqrt(float v);           // fast sqrt (bit trick + 2 Newton steps)
float flerp(float a, float b, float t);
float fclamp(float v, float lo, float hi);
float fabsf_(float v);
float fminf_(float a, float b);
float fmaxf_(float a, float b);
float approach(float cur, float target, float maxStep);
float wrap_pi(float a);

#define PI_F 3.14159265f
#define DEG2RAD (PI_F / 180.0f)
#define RAD2DEG (180.0f / PI_F)

// ---- Float vector (gameplay) ------------------------------------------------
struct Vec3f {
    float x, y, z;
};
static inline Vec3f v3(float x, float y, float z) { Vec3f r = {x, y, z}; return r; }
static inline Vec3f v3add(Vec3f a, Vec3f b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline Vec3f v3sub(Vec3f a, Vec3f b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline Vec3f v3scale(Vec3f a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float v3dot(Vec3f a, Vec3f b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec3f v3lerp(Vec3f a, Vec3f b, float t) {
    return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t);
}
float v3len(Vec3f a);
float v3dist2d(Vec3f a, Vec3f b);   // distance in the XZ (ground) plane
float v3len2d(Vec3f a);

// ---- Fixed vectors / matrices (renderer) -----------------------------------
struct Vec3x {
    fx x, y, z;
};
static inline Vec3x v3x(fx x, fx y, fx z) { Vec3x r = {x, y, z}; return r; }
static inline Vec3x v3x_from(Vec3f f) { return v3x(fx_from_float(f.x), fx_from_float(f.y), fx_from_float(f.z)); }
static inline Vec3x v3x_add(Vec3x a, Vec3x b) { return v3x(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline Vec3x v3x_sub(Vec3x a, Vec3x b) { return v3x(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline Vec3x v3x_scale(Vec3x a, fx s) { return v3x(fx_mul(a.x, s), fx_mul(a.y, s), fx_mul(a.z, s)); }

// 3x3 rotation (Q14 entries) + translation (16.16): row-major, columns are basis axes.
struct Mat34 {
    int32_t m[3][3];   // Q14
    Vec3x t;           // 16.16
};

void mat_identity(Mat34 *o);
// Rotation from Euler angles (applied in order: Z roll, X pitch, Y yaw  => R = Ry * Rx * Rz)
void mat_rot_yxz(Mat34 *o, int yaw, int pitch, int roll);
void mat_mul(Mat34 *o, const Mat34 *a, const Mat34 *b);      // o = a * b (b applied first)
Vec3x mat_apply(const Mat34 *m, Vec3x v);                     // m * v + t
Vec3x mat_rotate(const Mat34 *m, Vec3x v);                    // m * v (no translation)
// Rotate a vector given in 16.16 by Q14 matrix column (axis) i
static inline Vec3x mat_axis(const Mat34 *m, int i, fx len) {
    return v3x((fx)(((int64_t)m->m[0][i] * len) >> 14), (fx)(((int64_t)m->m[1][i] * len) >> 14),
               (fx)(((int64_t)m->m[2][i] * len) >> 14));
}

#endif
