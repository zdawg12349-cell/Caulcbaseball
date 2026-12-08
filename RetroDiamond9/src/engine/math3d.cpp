// RETRO DIAMOND 9 - math3d.cpp
#include "math3d.h"
#include <math.h>

int16_t g_sinTable[ANG_FULL];

void math_init(void) {
    static bool done = false;
    if (done) return;
    done = true;
    // Built once at startup: 4096 soft-float sin() calls (~a few ms on device).
    for (int i = 0; i < ANG_FULL; i++) {
        double s = sin((double)i * (2.0 * 3.14159265358979323846 / ANG_FULL));
        int v = (int)(s * 16384.0 + (s >= 0 ? 0.5 : -0.5));
        if (v > 16384) v = 16384;
        if (v < -16384) v = -16384;
        g_sinTable[i] = (int16_t)v;
    }
}

int ang_from_deg(float deg) { return (int)(deg * (ANG_FULL / 360.0f) + (deg >= 0 ? 0.5f : -0.5f)); }
int ang_from_rad(float rad) { return (int)(rad * (ANG_FULL / (2.0f * PI_F)) + (rad >= 0 ? 0.5f : -0.5f)); }

float fsin(float rad) { return (float)isin(ang_from_rad(rad)) * (1.0f / 16384.0f); }
float fcos(float rad) { return (float)icos(ang_from_rad(rad)) * (1.0f / 16384.0f); }

float fabsf_(float v) { return v < 0 ? -v : v; }
float fminf_(float a, float b) { return a < b ? a : b; }
float fmaxf_(float a, float b) { return a > b ? a : b; }
float flerp(float a, float b, float t) { return a + (b - a) * t; }
float fclamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float approach(float cur, float target, float maxStep) {
    if (cur < target) { cur += maxStep; if (cur > target) cur = target; }
    else if (cur > target) { cur -= maxStep; if (cur < target) cur = target; }
    return cur;
}

float wrap_pi(float a) {
    while (a > PI_F) a -= 2.0f * PI_F;
    while (a < -PI_F) a += 2.0f * PI_F;
    return a;
}

// atan2 approximation, max error ~0.005 rad
float fatan2(float y, float x) {
    float ax = fabsf_(x), ay = fabsf_(y);
    if (ax < 1e-9f && ay < 1e-9f) return 0.0f;
    float a = (ax > ay) ? ay / ax : ax / ay;
    float s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = 1.57079637f - r;
    if (x < 0) r = 3.14159274f - r;
    if (y < 0) r = -r;
    return r;
}

float fsqrt(float v) {
    if (v <= 0.0f) return 0.0f;
    union { float f; uint32_t i; } u;
    u.f = v;
    u.i = 0x1fbd1df5u + (u.i >> 1);   // initial guess
    float g = u.f;
    g = 0.5f * (g + v / g);
    g = 0.5f * (g + v / g);
    return g;
}

float v3len(Vec3f a) { return fsqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
float v3len2d(Vec3f a) { return fsqrt(a.x * a.x + a.z * a.z); }
float v3dist2d(Vec3f a, Vec3f b) {
    float dx = a.x - b.x, dz = a.z - b.z;
    return fsqrt(dx * dx + dz * dz);
}

// ---- Matrices ---------------------------------------------------------------
void mat_identity(Mat34 *o) {
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++) o->m[r][c] = (r == c) ? 16384 : 0;
    o->t = v3x(0, 0, 0);
}

// R = Ry(yaw) * Rx(pitch) * Rz(roll). Left-handed: +x right, +y up, +z forward.
// Positive yaw turns +z toward +x. Positive pitch tips +z downward (toward -y)... we
// use pitch to rotate +y toward +z (lean forward).
void mat_rot_yxz(Mat34 *o, int yaw, int pitch, int roll) {
    int32_t sy = isin(yaw), cy = icos(yaw);
    int32_t sp = isin(pitch), cp = icos(pitch);
    int32_t sr = isin(roll), cr = icos(roll);
    // Rx (pitch): y' = y*cp - z*sp ; z' = y*sp + z*cp
    // Rz (roll):  x' = x*cr - y*sr ; y' = x*sr + y*cr
    // Ry (yaw):   x' = x*cy + z*sy ; z' = -x*sy + z*cy
    // Compute M = Ry * Rx * Rz in Q14
    // Rx*Rz:
    int32_t a00 = cr, a01 = -sr, a02 = 0;
    int32_t a10 = (cp * sr) >> 14, a11 = (cp * cr) >> 14, a12 = -sp;
    int32_t a20 = (sp * sr) >> 14, a21 = (sp * cr) >> 14, a22 = cp;
    // Ry * A
    o->m[0][0] = (cy * a00 + sy * a20) >> 14;
    o->m[0][1] = (cy * a01 + sy * a21) >> 14;
    o->m[0][2] = (cy * a02 + sy * a22) >> 14;
    o->m[1][0] = a10;
    o->m[1][1] = a11;
    o->m[1][2] = a12;
    o->m[2][0] = (-sy * a00 + cy * a20) >> 14;
    o->m[2][1] = (-sy * a01 + cy * a21) >> 14;
    o->m[2][2] = (-sy * a02 + cy * a22) >> 14;
    o->t = v3x(0, 0, 0);
}

void mat_mul(Mat34 *o, const Mat34 *a, const Mat34 *b) {
    Mat34 r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            r.m[i][j] = (a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j]) >> 14;
    r.t = mat_apply(a, b->t);
    *o = r;
}

Vec3x mat_rotate(const Mat34 *m, Vec3x v) {
    Vec3x r;
    r.x = (fx)(((int64_t)m->m[0][0] * v.x + (int64_t)m->m[0][1] * v.y + (int64_t)m->m[0][2] * v.z) >> 14);
    r.y = (fx)(((int64_t)m->m[1][0] * v.x + (int64_t)m->m[1][1] * v.y + (int64_t)m->m[1][2] * v.z) >> 14);
    r.z = (fx)(((int64_t)m->m[2][0] * v.x + (int64_t)m->m[2][1] * v.y + (int64_t)m->m[2][2] * v.z) >> 14);
    return r;
}

Vec3x mat_apply(const Mat34 *m, Vec3x v) {
    Vec3x r = mat_rotate(m, v);
    r.x += m->t.x;
    r.y += m->t.y;
    r.z += m->t.z;
    return r;
}
