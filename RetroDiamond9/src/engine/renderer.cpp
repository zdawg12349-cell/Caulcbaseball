// RETRO DIAMOND 9 - renderer.cpp
#include "renderer.h"
#include "fastdiv.h"
#include <string.h>

RenderStats g_renderStats;

// ---- per-frame state --------------------------------------------------------
static Mat34 s_view;                // world -> view
static Vec3x s_camPos;
static int s_f;                     // focal length (pixels)
static int s_cxp, s_cyp;            // screen center (pixels)
static fx s_cx, s_cy;               // screen center (16.16)
static int s_W, s_H;
static int64_t s_gL, s_gR, s_gT, s_gB;   // guard-band plane constants
static const fx s_near = FX_ONE;          // 1 ft
static const fx s_far = 5000 * FX_ONE;
static int s_quality = QUALITY_HIGH;
static const Texture *s_tex[R_MAX_TEXTURES];
static int s_horizonY = 120;
static Vec3f s_camPosF;
static float s_fogStart = 420.0f, s_fogEnd = 3200.0f;
static int s_fogMax = 170;
static uint16_t s_fogColor;
static uint16_t s_skyRows[RAST_MAX_H];

// Sun direction (toward the sun), Q14
static int32_t s_Lx, s_Ly, s_Lz;

enum { OC_NEAR = 1, OC_LEFT = 2, OC_RIGHT = 4, OC_TOP = 8, OC_BOTTOM = 16, OC_FAR = 32 };

#define MAX_MESH_VERTS 1600
static Vec3x s_vv[MAX_MESH_VERTS];
static SVert s_sv[MAX_MESH_VERTS];
static uint8_t s_oc[MAX_MESH_VERTS];

void r_init(void) {
    math_init();
    // sun: from behind home plate's left, high in the sky
    float lx = -0.35f, ly = 0.85f, lz = -0.40f;
    float l = fsqrt(lx * lx + ly * ly + lz * lz);
    s_Lx = (int32_t)(lx / l * 16384);
    s_Ly = (int32_t)(ly / l * 16384);
    s_Lz = (int32_t)(lz / l * 16384);
    s_fogColor = rgb565(186, 214, 236);
    memset(s_tex, 0, sizeof(s_tex));
}

void r_set_quality(int q) { s_quality = q; }
int r_quality(void) { return s_quality; }
void r_set_texture(int slot, const Texture *t) {
    if (slot >= 0 && slot < R_MAX_TEXTURES) s_tex[slot] = t;
}

uint16_t r_light_q14(uint16_t base, int32_t nx, int32_t ny, int32_t nz) {
    int32_t d = (nx * s_Lx + ny * s_Ly + nz * s_Lz) >> 14;   // -16384..16384
    if (d < 0) d = d / 4;                                      // soft back light
    int k = 150 + ((d * 120) >> 14);                           // ~112..270
    return rgb565_scale(base, k);
}

uint16_t r_light(uint16_t base, Vec3f n) {
    float l = v3len(n);
    if (l < 1e-6f) return base;
    return r_light_q14(base, (int32_t)(n.x / l * 16384), (int32_t)(n.y / l * 16384), (int32_t)(n.z / l * 16384));
}

void r_begin(const Camera *cam, const RenderTarget *target) {
    memset(&g_renderStats, 0, sizeof(g_renderStats));
    memset(&g_rastStats, 0, sizeof(g_rastStats));
    rast_set_target(target);
    s_W = target->w;
    s_H = target->h;
    s_cxp = s_W / 2;
    s_cyp = s_H / 2;
    s_cx = (fx)(s_cxp << 16);
    s_cy = (fx)(s_cyp << 16);
    float fov = cam->curFov;
    if (fov < 10) fov = 10;
    if (fov > 120) fov = 120;
    float half = fov * 0.5f * DEG2RAD;
    s_f = (int)((float)s_cxp * fcos(half) / fsin(half) + 0.5f);
    // guard band: 1.5 screens beyond each edge
    int L = -s_W, R = 2 * s_W, T = -s_H, B = 2 * s_H;
    s_gL = s_cxp - L;
    s_gR = R - s_cxp;
    s_gT = s_cyp - T;
    s_gB = B - s_cyp;

    int yaw, pitch;
    camera_angles(cam, &yaw, &pitch);
    Mat34 c;
    mat_rot_yxz(&c, yaw, pitch, 0);
    // view rotation = transpose
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) s_view.m[i][j] = c.m[j][i];
    s_camPosF = cam->curPos;
    s_camPos = v3x_from(cam->curPos);
    Vec3x t = mat_rotate(&s_view, s_camPos);
    s_view.t = v3x(-t.x, -t.y, -t.z);

    // horizon row for the sky gradient
    int32_t sp = isin(pitch), cp = icos(pitch);
    if (cp < 200) cp = 200;
    s_horizonY = s_cyp - (int)(((int64_t)s_f * sp) / cp);
}

void r_clear_sky(void) {
    // zenith -> horizon gradient, haze band at the horizon
    const int zr = 52, zg = 116, zb = 210;     // zenith
    const int hr = 176, hg = 212, hb = 240;    // horizon
    int span = s_H;   // gradient height in rows above horizon
    for (int y = 0; y < s_H; y++) {
        int dy = s_horizonY - y;   // rows above horizon
        uint16_t c;
        if (dy <= 0) {
            c = rgb565(120, 150, 110);   // below horizon (normally covered by scenery)
        } else {
            int t = dy * 256 / span;
            if (t > 256) t = 256;
            c = rgb565(hr + ((zr - hr) * t >> 8), hg + ((zg - hg) * t >> 8), hb + ((zb - hb) * t >> 8));
        }
        s_skyRows[y] = c;
    }
    rast_clear_color_rows(s_skyRows);
    rast_clear_depth();
}

// ---- vertex processing ------------------------------------------------------
static inline uint8_t outcode(const Vec3x &v) {
    uint8_t oc = 0;
    int64_t z = v.z;
    if (v.z < s_near) oc |= OC_NEAR;
    if (v.z > s_far) oc |= OC_FAR;
    int64_t fx_ = (int64_t)s_f * v.x, fy_ = (int64_t)s_f * v.y;
    if (fx_ + s_gL * z < 0) oc |= OC_LEFT;
    if (s_gR * z - fx_ < 0) oc |= OC_RIGHT;
    if (s_gT * z - fy_ < 0) oc |= OC_TOP;
    if (fy_ + s_gB * z < 0) oc |= OC_BOTTOM;
    return oc;
}

static inline int32_t clampi(int64_t v, int32_t lim) {
    if (v > lim) return lim;
    if (v < -lim) return -lim;
    return (int32_t)v;
}

static inline void project(const Vec3x &v, SVert *o) {
    fx z = v.z < s_near ? s_near : v.z;
    int64_t inv = rd9_recip46(z);   // == (1 << 46) / z == 2^30 / z_ft
    int64_t xs = ((int64_t)v.x * inv) >> 30;
    int64_t ys = ((int64_t)v.y * inv) >> 30;
    o->x = s_cx + clampi(xs * s_f, 0x3FFFFFFF);
    o->y = s_cy - clampi(ys * s_f, 0x3FFFFFFF);
    o->d = (int32_t)inv;
}

static inline Vec3x to_view(const Vec3x &w) { return mat_apply(&s_view, w); }

// ---- clipping -----------------------------------------------------------------
struct CV {
    fx x, y, z;
    int32_t u, v;
};

static inline int64_t plane_dist(int plane, const CV &p) {
    int64_t z = p.z;
    switch (plane) {
    case OC_NEAR: return (int64_t)p.z - s_near;
    case OC_LEFT: return (int64_t)s_f * p.x + s_gL * z;
    case OC_RIGHT: return s_gR * z - (int64_t)s_f * p.x;
    case OC_TOP: return s_gT * z - (int64_t)s_f * p.y;
    default: return (int64_t)s_f * p.y + s_gB * z;   // OC_BOTTOM
    }
}

#define CLIP_MAX 20
static int clip_poly(CV *in, int n, CV *tmp, int planes, CV **out) {
    CV *src = in, *dst = tmp;
    static const int order[5] = {OC_NEAR, OC_LEFT, OC_RIGHT, OC_TOP, OC_BOTTOM};
    for (int pi = 0; pi < 5 && n >= 3; pi++) {
        int plane = order[pi];
        if (!(planes & plane)) continue;
        int m = 0;
        for (int i = 0; i < n; i++) {
            const CV &a = src[i];
            const CV &b = src[(i + 1) % n];
            int64_t da = plane_dist(plane, a), db = plane_dist(plane, b);
            if (da >= 0 && m < CLIP_MAX) dst[m++] = a;
            if ((da >= 0) != (db >= 0) && m < CLIP_MAX) {
                int64_t den = da - db;
                int64_t t = rd9_div64(da << 16, den);   // 0..65536
                CV r;
                r.x = a.x + (fx)(((int64_t)(b.x - a.x) * t) >> 16);
                r.y = a.y + (fx)(((int64_t)(b.y - a.y) * t) >> 16);
                r.z = a.z + (fx)(((int64_t)(b.z - a.z) * t) >> 16);
                r.u = a.u + (int32_t)(((int64_t)(b.u - a.u) * t) >> 16);
                r.v = a.v + (int32_t)(((int64_t)(b.v - a.v) * t) >> 16);
                dst[m++] = r;
            }
        }
        n = m;
        CV *sw = src; src = dst; dst = sw;
    }
    *out = src;
    return n;
}

static inline int64_t signed_area(const SVert *v, int n) {
    int64_t a = 0;
    for (int i = 0; i < n; i++) {
        const SVert &p = v[i], &q = v[(i + 1 == n) ? 0 : i + 1];
        a += (int64_t)(p.x >> 4) * (q.y >> 4) - (int64_t)(q.x >> 4) * (p.y >> 4);
    }
    return a;
}

static inline uint16_t apply_fog(uint16_t c, fx zavg, int flags) {
    if (flags & PF_NOFOG) return c;
    float z = fx_to_float(zavg);
    if (z <= s_fogStart) return c;
    int t = (int)((z - s_fogStart) * 256.0f / (s_fogEnd - s_fogStart));
    if (t > s_fogMax) t = s_fogMax;
    return rgb565_lerp(c, s_fogColor, t);
}

static void raster_out(SVert *sv, int n, uint16_t color, int flags, const Texture *tex) {
    int rf;
    if (flags & PF_GROUND) rf = 0;
    else rf = RAST_DEPTH_TEST | RAST_DEPTH_WRITE;
    if ((flags & PF_TEXTURED) && tex) rf |= RAST_TEXTURED;
    if (flags & PF_SHADOW) {
        // Shadow: darken pixels inside the polygon (no depth)
        const RenderTarget *rt = rast_target();
        // Render polygon coverage by rasterizing into spans via a cheap trick:
        // draw with a sentinel color into nothing is not possible, so do manual spans.
        int32_t ymin = sv[0].y, ymax = sv[0].y;
        for (int i = 1; i < n; i++) {
            if (sv[i].y < ymin) ymin = sv[i].y;
            if (sv[i].y > ymax) ymax = sv[i].y;
        }
        int iy0 = (ymin + 0x7FFF) >> 16, iy1 = (ymax + 0x7FFF) >> 16;
        if (iy0 < 0) iy0 = 0;
        if (iy1 > rt->h) iy1 = rt->h;
        for (int y = iy0; y < iy1; y++) {
            int32_t yc = ((int32_t)y << 16) + 0x8000;
            int32_t xl = 0x7FFFFFFF, xr = -0x7FFFFFFF;
            for (int i = 0; i < n; i++) {
                const SVert &a = sv[i], &b = sv[(i + 1) % n];
                int32_t ya = a.y, yb = b.y;
                if ((yc >= ya && yc < yb) || (yc >= yb && yc < ya)) {
                    int32_t x = a.x + (int32_t)rd9_div64((int64_t)(b.x - a.x) * (yc - ya), yb - ya);
                    if (x < xl) xl = x;
                    if (x > xr) xr = x;
                }
            }
            int xs = (xl + 0x7FFF) >> 16, xe = (xr + 0x7FFF) >> 16;
            if (xs < 0) xs = 0;
            if (xe > rt->w) xe = rt->w;
            uint16_t *p = rt->color + y * rt->w;
            for (int x = xs; x < xe; x++) p[x] = (uint16_t)(p[x] - ((p[x] >> 2) & 0x39E7) - ((p[x] >> 3) & 0x18E3));
        }
        return;
    }
    rast_polygon(sv, n, color, rf, tex);
    g_renderStats.polysDrawn++;
}

// Process one polygon given view-space vertices (+uv), all outcodes known.
static void draw_view_poly(const Vec3x *vv, const int32_t (*uv)[2], int n, uint8_t ocOr, uint16_t color, int flags,
                           const Texture *tex, const SVert *pre) {
    SVert sv[CLIP_MAX];
    int m = n;
    fx zsum = 0;
    if (ocOr & (OC_NEAR | OC_LEFT | OC_RIGHT | OC_TOP | OC_BOTTOM)) {
        CV a[CLIP_MAX], b[CLIP_MAX];
        for (int i = 0; i < n; i++) {
            a[i].x = vv[i].x; a[i].y = vv[i].y; a[i].z = vv[i].z;
            a[i].u = uv ? uv[i][0] : 0;
            a[i].v = uv ? uv[i][1] : 0;
        }
        CV *res;
        m = clip_poly(a, n, b, ocOr, &res);
        if (m < 3) return;
        g_renderStats.polysClipped++;
        for (int i = 0; i < m; i++) {
            Vec3x p = v3x(res[i].x, res[i].y, res[i].z);
            project(p, &sv[i]);
            sv[i].u = res[i].u;
            sv[i].v = res[i].v;
            zsum += res[i].z / m;
        }
    } else {
        for (int i = 0; i < n; i++) {
            if (pre) sv[i] = pre[i];
            else project(vv[i], &sv[i]);
            sv[i].u = uv ? uv[i][0] : 0;
            sv[i].v = uv ? uv[i][1] : 0;
            zsum += vv[i].z / n;
        }
    }
    if (!(flags & (PF_DOUBLE | PF_GROUND | PF_SHADOW))) {
        if (signed_area(sv, m) <= 0) return;
    }
    raster_out(sv, m, apply_fog(color, zsum, flags), flags, tex);
}

bool r_sphere_visible(Vec3f c, float radius) {
    Vec3x v = to_view(v3x_from(c));
    fx r = fx_from_float(radius);
    if (v.z + r < s_near) return false;
    if (v.z - r > s_far) return false;
    // side planes (screen edges, not the guard band), approximate with normalized planes
    float z = fx_to_float(v.z), x = fx_to_float(v.x), y = fx_to_float(v.y);
    float f = (float)s_f;
    float nl = fsqrt(f * f + (float)(s_cxp * s_cxp));
    float nt = fsqrt(f * f + (float)(s_cyp * s_cyp));
    if ((f * x + s_cxp * z) / nl < -radius) return false;
    if ((s_cxp * z - f * x) / nl < -radius) return false;
    if ((s_cyp * z - f * y) / nt < -radius) return false;
    if ((f * y + s_cyp * z) / nt < -radius) return false;
    return true;
}

void r_draw_mesh(const Mesh *m) {
    if (s_quality < m->minQuality) return;
    if (!r_sphere_visible(v3(fx_to_float(m->center.x), fx_to_float(m->center.y), fx_to_float(m->center.z)),
                          fx_to_float(m->radius))) {
        g_renderStats.meshesCulled++;
        return;
    }
    g_renderStats.meshesDrawn++;
    int nv = m->nverts > MAX_MESH_VERTS ? MAX_MESH_VERTS : m->nverts;
    for (int i = 0; i < nv; i++) {
        s_vv[i] = to_view(m->verts[i]);
        s_oc[i] = outcode(s_vv[i]);
        // pre-projected vertices are only used by polygons that need no clipping
        if (!(s_oc[i] & 0x1F)) project(s_vv[i], &s_sv[i]);
    }
    g_renderStats.vertsTransformed += nv;
    const bool texOn = s_quality >= QUALITY_HIGH;
    for (int p = 0; p < m->npolys; p++) {
        const MeshPoly &mp = m->polys[p];
        if (s_quality < mp.minQuality) continue;
        g_renderStats.polysSubmitted++;
        uint8_t ocAnd = 0xFF, ocOr = 0;
        for (int i = 0; i < mp.n; i++) {
            ocAnd &= s_oc[mp.v[i]];
            ocOr |= s_oc[mp.v[i]];
        }
        if (ocAnd) continue;
        Vec3x vv[4];
        SVert pre[4];
        int32_t uv[4][2];
        for (int i = 0; i < mp.n; i++) {
            vv[i] = s_vv[mp.v[i]];
            pre[i] = s_sv[mp.v[i]];
            uv[i][0] = (int32_t)mp.uv[i][0] << 16;
            uv[i][1] = (int32_t)mp.uv[i][1] << 16;
        }
        int flags = mp.flags;
        const Texture *tex = 0;
        uint16_t color = mp.color;
        if (flags & PF_TEXTURED) {
            tex = s_tex[mp.tex];
            if (!texOn || !tex) {
                flags &= ~PF_TEXTURED;
                if (tex) color = tex->avg;
                tex = 0;
            }
        }
        draw_view_poly(vv, (flags & PF_TEXTURED) ? uv : 0, mp.n, ocOr, color, flags, tex, (ocOr & 0x1F) ? 0 : pre);
    }
}

void r_draw_poly(const Vec3x *w, int n, uint16_t color, int flags) {
    if (n > 8) n = 8;
    Vec3x vv[8];
    uint8_t ocAnd = 0xFF, ocOr = 0;
    for (int i = 0; i < n; i++) {
        vv[i] = to_view(w[i]);
        uint8_t oc = outcode(vv[i]);
        ocAnd &= oc;
        ocOr |= oc;
    }
    g_renderStats.polysSubmitted++;
    if (ocAnd) return;
    draw_view_poly(vv, 0, n, ocOr, color, flags, 0, 0);
}

// Box faces: corner index bits: 1 = +x, 2 = +y, 4 = +z
static const uint8_t kBoxFaces[6][4] = {
    {3, 7, 5, 1},   // +x
    {6, 2, 0, 4},   // -x
    {6, 7, 3, 2},   // +y
    {5, 4, 0, 1},   // -y
    {7, 6, 4, 5},   // +z
    {2, 3, 1, 0},   // -z
};

void r_draw_box(const Mat34 *m, fx hx, fx hy, fx hz, uint16_t color, const uint16_t *faceColors) {
    Vec3x c = to_view(m->t);
    fx rad = hx + hy + hz;
    if (c.z + rad < s_near || c.z - rad > s_far) return;
    // quick screen-side reject
    {
        int64_t z = c.z + rad;
        int64_t fxv = (int64_t)s_f * c.x, fyv = (int64_t)s_f * c.y;
        int64_t pr = (int64_t)rad * (s_f + s_cxp);
        if (fxv + (int64_t)s_cxp * z + pr < 0) return;
        if ((int64_t)s_cxp * z - fxv + pr < 0) return;
        int64_t prv = (int64_t)rad * (s_f + s_cyp);
        if ((int64_t)s_cyp * z - fyv + prv < 0) return;
        if (fyv + (int64_t)s_cyp * z + prv < 0) return;
    }
    // world-space half axes, then rotate into view space
    Vec3x wa[3] = {mat_axis(m, 0, hx), mat_axis(m, 1, hy), mat_axis(m, 2, hz)};
    Vec3x a[3];
    for (int i = 0; i < 3; i++) a[i] = mat_rotate(&s_view, wa[i]);
    Vec3x corner[8];
    uint8_t oc[8];
    for (int i = 0; i < 8; i++) {
        Vec3x p = c;
        for (int k = 0; k < 3; k++) {
            if (i & (1 << k)) p = v3x_add(p, a[k]);
            else p = v3x_sub(p, a[k]);
        }
        corner[i] = p;
        oc[i] = outcode(p);
    }
    g_renderStats.vertsTransformed += 8;
    for (int f = 0; f < 6; f++) {
        int axis = f >> 1;
        int sign = (f & 1) ? -1 : 1;
        // visibility: dot(n, faceCenter) < 0
        Vec3x n = a[axis];
        if (sign < 0) n = v3x(-n.x, -n.y, -n.z);
        Vec3x fc = v3x_add(c, n);
        int64_t d = ((int64_t)(n.x >> 6) * (fc.x >> 6)) + ((int64_t)(n.y >> 6) * (fc.y >> 6)) +
                    ((int64_t)(n.z >> 6) * (fc.z >> 6));
        if (d >= 0) continue;
        const uint8_t *fi = kBoxFaces[f];
        uint8_t ocAnd = 0xFF, ocOr = 0;
        Vec3x vv[4];
        for (int i = 0; i < 4; i++) {
            vv[i] = corner[fi[i]];
            ocAnd &= oc[fi[i]];
            ocOr |= oc[fi[i]];
        }
        if (ocAnd) continue;
        uint16_t col;
        if (faceColors) col = faceColors[f];
        else col = color;
        // per-face lighting from the world normal (matrix column)
        int32_t nx = m->m[0][axis] * sign, ny = m->m[1][axis] * sign, nz = m->m[2][axis] * sign;
        col = r_light_q14(col, nx, ny, nz);
        g_renderStats.polysSubmitted++;
        draw_view_poly(vv, 0, 4, ocOr, col, PF_DOUBLE, 0, 0);
    }
}

bool r_project(Vec3f p, int *sx, int *sy) {
    Vec3x v = to_view(v3x_from(p));
    if (v.z < s_near) return false;
    SVert s;
    project(v, &s);
    *sx = s.x >> 16;
    *sy = s.y >> 16;
    return true;
}

float r_view_depth(Vec3f p) { return fx_to_float(to_view(v3x_from(p)).z); }

float r_pixels_per_foot(Vec3f p) {
    float z = r_view_depth(p);
    if (z < 1.0f) z = 1.0f;
    return (float)s_f / z;
}

void r_draw_ball(Vec3f p, float radius) {
    Vec3x v = to_view(v3x_from(p));
    if (v.z < s_near) return;
    SVert s;
    project(v, &s);
    int sx = s.x >> 16, sy = s.y >> 16;
    if (sx < -8 || sy < -8 || sx > s_W + 8 || sy > s_H + 8) return;
    float pr = (float)s_f * radius / fx_to_float(v.z);
    int r = (int)(pr + 0.5f);
    uint16_t white = rgb565(250, 250, 245), shade = rgb565(196, 196, 186);
    if (r <= 1) {
        // tiny: 2x2 bright square with depth, plus dark outline pixel for contrast
        const RenderTarget *rt = rast_target();
        for (int dy = 0; dy < 2; dy++)
            for (int dx = 0; dx < 2; dx++) {
                int x = sx + dx, y = sy + dy;
                if ((unsigned)x >= (unsigned)rt->w || (unsigned)y >= (unsigned)rt->h) continue;
                int idx = y * rt->w + x;
                if (s.d > rt->depth[idx]) { rt->depth[idx] = s.d; rt->color[idx] = white; }
            }
        return;
    }
    rast_disc_depth(sx, sy, r, s.d, white, shade);
    if (r >= 4) {   // seams
        uint16_t red = rgb565(210, 40, 40);
        rast_pixel(sx - r / 2, sy - r / 3, red);
        rast_pixel(sx - r / 2 + 1, sy, red);
        rast_pixel(sx + r / 2, sy + r / 3, red);
        rast_pixel(sx + r / 2 - 1, sy, red);
    }
}

void r_draw_dot(Vec3f p, int size, uint16_t color) {
    Vec3x v = to_view(v3x_from(p));
    if (v.z < s_near) return;
    SVert s;
    project(v, &s);
    int sx = s.x >> 16, sy = s.y >> 16;
    const RenderTarget *rt = rast_target();
    for (int dy = 0; dy < size; dy++)
        for (int dx = 0; dx < size; dx++) {
            int x = sx + dx, y = sy + dy;
            if ((unsigned)x >= (unsigned)rt->w || (unsigned)y >= (unsigned)rt->h) continue;
            int idx = y * rt->w + x;
            if (!rt->depth || s.d > rt->depth[idx]) rt->color[idx] = color;
        }
}
