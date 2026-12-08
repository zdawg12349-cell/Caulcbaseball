// RETRO DIAMOND 9 - stadium.cpp
// "Diamond Park": everything here is generated at startup from a handful of
// dimensions, then drawn as static fixed-point meshes. Field surfaces are drawn
// as ordered ground layers (no depth test, no depth write); structures use the
// z-buffer and are split into chunks with bounding spheres for frustum culling.
#include "stadium.h"
#include "../system/rng.h"
#include <string.h>

const Vec3f kBasePos[4] = {
    {0.0f, 0.0f, 0.0f},
    {63.64f, 0.0f, 63.64f},
    {0.0f, 0.0f, 127.28f},
    {-63.64f, 0.0f, 63.64f},
};

#define ST_MAX_VERTS 7000
#define ST_MAX_POLYS 5000
#define ST_MAX_MESHES 96

static Vec3x s_verts[ST_MAX_VERTS];
static MeshPoly s_polys[ST_MAX_POLYS];
static Mesh s_meshes[ST_MAX_MESHES];
static int s_nv = 0, s_np = 0, s_nm = 0;
static int s_mv0 = 0, s_mp0 = 0;
static int s_groundMesh = -1;
static int s_firstStructMesh = 0;

// textures
static uint16_t s_crowdA[32 * 32];
static uint16_t s_crowdB[32 * 32];
static uint16_t s_board[128 * 32];
static Texture s_texCrowdA, s_texCrowdB, s_texBoard;
enum { TEX_CROWD_A = 0, TEX_CROWD_B = 1, TEX_BOARD = 2 };

// ---- geometry helpers ---------------------------------------------------------
static inline Vec3f P(float r, float phi, float y = 0.0f) { return v3(r * fsin(phi), y, r * fcos(phi)); }

float stadium_fence_dist(float phi) {
    float t = phi / (45.0f * DEG2RAD);
    if (t > 1.0f) t = 1.0f;
    if (t < -1.0f) t = -1.0f;
    return 404.0f - 74.0f * t * t;
}

float stadium_spray_angle(Vec3f p) { return fatan2(p.x, p.z); }

bool stadium_is_fair(Vec3f p) { return p.z >= (p.x < 0 ? -p.x : p.x) - 0.01f; }

// side walls: 60 ft off the foul lines, joined by a radius-60 arc behind home
static const float kSideOffset = 60.0f;

bool stadium_in_play_area(Vec3f p) {
    float ax = p.x < 0 ? -p.x : p.x;
    // behind home: inside radius 60
    if (p.z < 0 && ax <= 42.43f) {
        if (p.x * p.x + p.z * p.z > 60.0f * 60.0f) {
            // beyond the arc only valid where side walls apply
            if (ax - p.z > kSideOffset * 1.41421f) return false;
            if (p.z < -42.43f) return false;
        }
    }
    if (ax - p.z > kSideOffset * 1.41421f) return false;   // beyond side walls
    // fair-side beyond the fence?
    if (p.z >= ax) {
        float r = fsqrt(p.x * p.x + p.z * p.z);
        if (r > stadium_fence_dist(stadium_spray_angle(p))) return false;
    } else {
        // foul side: limited by the extension of the fence into foul ground
        float r = fsqrt(p.x * p.x + p.z * p.z);
        if (r > 340.0f) return false;
    }
    return true;
}

float stadium_ground_height(Vec3f p) {
    float dx = p.x, dz = p.z - MOUND_Z;
    float d2 = dx * dx + dz * dz;
    if (d2 > 81.0f) return 0.0f;
    float d = fsqrt(d2);
    if (d < 3.0f) return MOUND_HEIGHT;
    return MOUND_HEIGHT * (9.0f - d) / 6.0f;
}

// ---- mesh builder -------------------------------------------------------------
static void mesh_begin(void) {
    s_mv0 = s_nv;
    s_mp0 = s_np;
}

static int V(Vec3f p) {
    if (s_nv >= ST_MAX_VERTS) return 0;
    s_verts[s_nv] = v3x_from(p);
    return (s_nv++) - s_mv0;
}

static Vec3f vf(int localIdx) {
    Vec3x v = s_verts[s_mv0 + localIdx];
    return v3(fx_to_float(v.x), fx_to_float(v.y), fx_to_float(v.z));
}

static MeshPoly *poly(int n, const int *idx, uint16_t color, int flags, int minQ, bool lit) {
    if (s_np >= ST_MAX_POLYS) return 0;
    MeshPoly *p = &s_polys[s_np++];
    memset(p, 0, sizeof(*p));
    p->n = (uint8_t)n;
    for (int i = 0; i < n; i++) p->v[i] = (uint16_t)idx[i];
    p->flags = (uint8_t)flags;
    p->minQuality = (uint8_t)minQ;
    if (lit) {
        Vec3f a = vf(idx[0]), b = vf(idx[1]), c = vf(idx[2]);
        Vec3f e1 = v3sub(b, a), e2 = v3sub(c, a);
        Vec3f nrm = v3(e1.y * e2.z - e1.z * e2.y, e1.z * e2.x - e1.x * e2.z, e1.x * e2.y - e1.y * e2.x);
        p->color = r_light(color, nrm);
    } else {
        p->color = color;
    }
    return p;
}

static MeshPoly *quadI(int a, int b, int c, int d, uint16_t color, int flags = 0, int minQ = 0, bool lit = true) {
    int idx[4] = {a, b, c, d};
    return poly(4, idx, color, flags, minQ, lit);
}
static MeshPoly *triI(int a, int b, int c, uint16_t color, int flags = 0, int minQ = 0, bool lit = true) {
    int idx[3] = {a, b, c};
    return poly(3, idx, color, flags, minQ, lit);
}
static MeshPoly *quadP(Vec3f a, Vec3f b, Vec3f c, Vec3f d, uint16_t color, int flags = 0, int minQ = 0, bool lit = true) {
    return quadI(V(a), V(b), V(c), V(d), color, flags, minQ, lit);
}
// ground layer polygon (convex, n <= 4 per MeshPoly; larger polys are fanned)
static void groundPoly(const Vec3f *pts, int n, uint16_t color, int minQ = 0) {
    int base = V(pts[0]);
    int prev = V(pts[1]);
    for (int i = 2; i < n; i++) {
        int cur = V(pts[i]);
        if (i + 1 < n) {
            int nxt = V(pts[i + 1]);
            quadI(base, prev, cur, nxt, color, PF_GROUND, minQ, false);
            prev = nxt;
            i++;
        } else {
            triI(base, prev, cur, color, PF_GROUND, minQ, false);
            prev = cur;
        }
    }
}

static void groundDisc(Vec3f c, float r, int segs, uint16_t color, int minQ = 0) {
    Vec3f pts[32];
    if (segs > 32) segs = 32;
    for (int i = 0; i < segs; i++) {
        float a = (float)i / segs * 2.0f * PI_F;
        pts[i] = v3(c.x + r * fsin(a), c.y, c.z + r * fcos(a));
    }
    groundPoly(pts, segs, color, minQ);
}

static void groundRect(float x0, float z0, float x1, float z1, uint16_t color, int minQ = 0) {
    Vec3f pts[4] = {v3(x0, 0, z0), v3(x1, 0, z0), v3(x1, 0, z1), v3(x0, 0, z1)};
    groundPoly(pts, 4, color, minQ);
}

static void mesh_end(int minQ) {
    if (s_nm >= ST_MAX_MESHES) return;
    Mesh *m = &s_meshes[s_nm++];
    m->verts = &s_verts[s_mv0];
    m->nverts = s_nv - s_mv0;
    m->polys = &s_polys[s_mp0];
    m->npolys = s_np - s_mp0;
    m->minQuality = (uint8_t)minQ;
    // bounds
    float minx = 1e9f, miny = 1e9f, minz = 1e9f, maxx = -1e9f, maxy = -1e9f, maxz = -1e9f;
    for (int i = 0; i < m->nverts; i++) {
        Vec3f p = vf(i);
        if (p.x < minx) minx = p.x;
        if (p.y < miny) miny = p.y;
        if (p.z < minz) minz = p.z;
        if (p.x > maxx) maxx = p.x;
        if (p.y > maxy) maxy = p.y;
        if (p.z > maxz) maxz = p.z;
    }
    Vec3f c = v3((minx + maxx) * 0.5f, (miny + maxy) * 0.5f, (minz + maxz) * 0.5f);
    float r = 0;
    for (int i = 0; i < m->nverts; i++) {
        float d = v3len(v3sub(vf(i), c));
        if (d > r) r = d;
    }
    m->center = v3x_from(c);
    m->radius = fx_from_float(r + 1.0f);
}

// Lit box (axis aligned, optional yaw) as part of the current mesh
static void boxMesh(Vec3f c, float hx, float hy, float hz, float yawRad, uint16_t color, int minQ = 0,
                    uint16_t topColor = 0, bool noBottom = true) {
    float s = fsin(yawRad), co = fcos(yawRad);
    Vec3f ax = v3(co * hx, 0, -s * hx), az = v3(s * hz, 0, co * hz), ay = v3(0, hy, 0);
    int idx[8];
    for (int i = 0; i < 8; i++) {
        Vec3f p = c;
        p = v3add(p, (i & 1) ? ax : v3scale(ax, -1));
        p = v3add(p, (i & 2) ? ay : v3scale(ay, -1));
        p = v3add(p, (i & 4) ? az : v3scale(az, -1));
        idx[i] = V(p);
    }
    static const uint8_t f[6][4] = {{3, 7, 5, 1}, {6, 2, 0, 4}, {6, 7, 3, 2}, {5, 4, 0, 1}, {7, 6, 4, 5}, {2, 3, 1, 0}};
    for (int k = 0; k < 6; k++) {
        if (k == 3 && noBottom) continue;
        uint16_t col = (k == 2 && topColor) ? topColor : color;
        quadI(idx[f[k][0]], idx[f[k][1]], idx[f[k][2]], idx[f[k][3]], col, 0, minQ, true);
    }
}

// ---- procedural textures ------------------------------------------------------
static void make_crowd(uint16_t *tex, uint16_t seat, uint32_t seed) {
    Rng r;
    rng_seed(&r, seed);
    static const uint8_t shirts[][3] = {{220, 40, 40},  {250, 250, 250}, {40, 80, 200},  {250, 210, 40},
                                        {40, 160, 70},  {240, 120, 30},  {150, 60, 170}, {30, 30, 40},
                                        {120, 200, 240}, {200, 200, 200}};
    static const uint8_t skins[][3] = {{240, 200, 160}, {200, 150, 110}, {150, 100, 70}, {100, 66, 46}};
    uint16_t step = rgb565_scale(seat, 150);
    for (int y = 0; y < 32; y++)
        for (int x = 0; x < 32; x++) tex[y * 32 + x] = ((y & 7) == 7) ? step : seat;
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 8; col++) {
            if (rng_range(&r, 100) < 18) continue;   // empty seat
            int x0 = col * 4 + (int)rng_range(&r, 2), y0 = row * 8 + 1;
            const uint8_t *sh = shirts[rng_range(&r, 10)];
            const uint8_t *sk = skins[rng_range(&r, 4)];
            uint16_t shirt = rgb565(sh[0], sh[1], sh[2]);
            uint16_t skin = rgb565(sk[0], sk[1], sk[2]);
            uint16_t hair = rng_range(&r, 3) == 0 ? rgb565(200, 170, 90) : rgb565(50, 36, 26);
            bool cap = rng_range(&r, 4) == 0;
            for (int dx = 0; dx < 3; dx++) {
                int x = (x0 + dx) & 31;
                if (dx > 0) {
                    tex[(y0 + 0) * 32 + x] = cap ? rgb565(40, 60, 160) : hair;
                    tex[(y0 + 1) * 32 + x] = skin;
                }
                tex[(y0 + 2) * 32 + x] = shirt;
                tex[(y0 + 3) * 32 + x] = shirt;
                tex[(y0 + 4) * 32 + x] = rgb565_scale(shirt, 200);
            }
        }
    }
}

static uint16_t avg_color(const uint16_t *t, int n) {
    uint32_t r = 0, g = 0, b = 0;
    for (int i = 0; i < n; i++) {
        r += t[i] >> 11;
        g += (t[i] >> 5) & 63;
        b += t[i] & 31;
    }
    return (uint16_t)(((r / n) << 11) | ((g / n) << 5) | (b / n));
}

uint16_t *stadium_scoreboard_pixels(void) { return s_board; }
void stadium_scoreboard_dirty(void) { s_texBoard.avg = avg_color(s_board, 128 * 32); }

// ---- the build ----------------------------------------------------------------
static const int ARC_SEGS = 24;

// Side/backstop polyline (right corner -> behind home -> left corner), clockwise from above
#define SIDE_PTS 23
static Vec3f s_side[SIDE_PTS];

static void build_side_polyline(void) {
    // right side: from (275.7,190.9) to (42.43,-42.43) in 7 segments
    Vec3f a = v3(275.7f, 0, 190.9f), b = v3(42.43f, 0, -42.43f);
    int k = 0;
    for (int i = 0; i < 7; i++) s_side[k++] = v3lerp(a, b, (float)i / 7.0f);
    // arc behind home: phi 135 -> 225 degrees (radius 60), 8 segments
    for (int i = 0; i <= 8; i++) s_side[k++] = P(60.0f, (135.0f + 90.0f * i / 8.0f) * DEG2RAD);
    // left side back up
    Vec3f c = v3(-42.43f, 0, -42.43f), d = v3(-275.7f, 0, 190.9f);
    for (int i = 1; i <= 7; i++) s_side[k++] = v3lerp(c, d, (float)i / 7.0f);
}

static Vec3f outward_normal(const Vec3f *pts, int n, int i) {
    // average of adjacent edge normals (clockwise polyline => outward = (-dz, dx))
    Vec3f nsum = v3(0, 0, 0);
    if (i > 0) {
        Vec3f d = v3sub(pts[i], pts[i - 1]);
        float l = v3len2d(d);
        nsum = v3add(nsum, v3(-d.z / l, 0, d.x / l));
    }
    if (i + 1 < n) {
        Vec3f d = v3sub(pts[i + 1], pts[i]);
        float l = v3len2d(d);
        nsum = v3add(nsum, v3(-d.z / l, 0, d.x / l));
    }
    float l = v3len2d(nsum);
    return v3(nsum.x / l, 0, nsum.z / l);
}

static void build_ground(void) {
    mesh_begin();
    const uint16_t outer = r_light(rgb565(92, 120, 76), v3(0, 1, 0));
    const uint16_t foulGrass = r_light(rgb565(74, 148, 60), v3(0, 1, 0));
    const uint16_t grassA = r_light(rgb565(80, 162, 64), v3(0, 1, 0));
    const uint16_t grassB = r_light(rgb565(66, 140, 54), v3(0, 1, 0));
    const uint16_t dirt = r_light(rgb565(190, 132, 86), v3(0, 1, 0));
    const uint16_t moundDirt = r_light(rgb565(196, 126, 80), v3(0, 1, 0));
    const uint16_t track = r_light(rgb565(160, 110, 74), v3(0, 1, 0));
    const uint16_t chalk = rgb565(250, 250, 244);
    const uint16_t concourse = r_light(rgb565(140, 138, 132), v3(0, 1, 0));

    // 1. outer ground (to the horizon)
    {
        Vec3f pts[16];
        for (int i = 0; i < 16; i++) pts[i] = P(4500.0f, (float)i / 16.0f * 2.0f * PI_F);
        groundPoly(pts, 16, outer);
    }
    // 1b. concourse ring under the stands
    {
        Vec3f pts[16];
        for (int i = 0; i < 16; i++) pts[i] = v3add(P(560.0f, (float)i / 16.0f * 2.0f * PI_F), v3(0, 0, 150));
        groundPoly(pts, 16, concourse);
    }
    // 2. playing field grass: fan from field center over the wall loop
    {
        Vec3f loop[64];
        int n = 0;
        for (int i = 0; i <= ARC_SEGS; i++) {
            float phi = (-45.0f + 90.0f * i / ARC_SEGS) * DEG2RAD;
            loop[n++] = P(stadium_fence_dist(phi), phi);
        }
        for (int i = 0; i < SIDE_PTS; i++) loop[n++] = s_side[i];
        Vec3f c = v3(0, 0, 130);
        int ci = V(c);
        for (int i = 0; i < n; i++) {
            int a = V(loop[i]), b = V(loop[(i + 1) % n]);
            triI(ci, a, b, foulGrass, PF_GROUND, 0, false);
        }
    }
    // 3. mowing pattern in fair territory (checkerboard of arc bands)
    {
        const int SEG = 12, BANDS = 8;
        int idx[SEG + 1][BANDS + 1];
        for (int s = 0; s <= SEG; s++) {
            float phi = (-45.0f + 90.0f * s / SEG) * DEG2RAD;
            float rin = 96.0f, rout = stadium_fence_dist(phi) - 14.0f;
            for (int b = 0; b <= BANDS; b++) idx[s][b] = V(P(rin + (rout - rin) * b / BANDS, phi));
        }
        for (int s = 0; s < SEG; s++)
            for (int b = 0; b < BANDS; b++)
                quadI(idx[s][b], idx[s + 1][b], idx[s + 1][b + 1], idx[s][b + 1], ((s + b) & 1) ? grassA : grassB,
                      PF_GROUND, QUALITY_MEDIUM, false);
    }
    // 4. warning track (outfield)
    for (int i = 0; i < ARC_SEGS; i++) {
        float p0 = (-45.0f + 90.0f * i / ARC_SEGS) * DEG2RAD, p1 = (-45.0f + 90.0f * (i + 1) / ARC_SEGS) * DEG2RAD;
        float r0 = stadium_fence_dist(p0), r1 = stadium_fence_dist(p1);
        Vec3f pts[4] = {P(r0 - 14, p0), P(r1 - 14, p1), P(r1 + 1, p1), P(r0 + 1, p0)};
        groundPoly(pts, 4, track);
    }
    // warning track along side walls
    for (int i = 0; i + 1 < SIDE_PTS; i++) {
        Vec3f n0 = outward_normal(s_side, SIDE_PTS, i), n1 = outward_normal(s_side, SIDE_PTS, i + 1);
        Vec3f pts[4] = {v3sub(s_side[i], v3scale(n0, 9)), v3sub(s_side[i + 1], v3scale(n1, 9)),
                        v3add(s_side[i + 1], v3scale(n1, 1)), v3add(s_side[i], v3scale(n0, 1))};
        groundPoly(pts, 4, track);
    }
    // 5. infield dirt: bounded by the foul lines offset 3 ft outward and a 95 ft arc around the rubber
    {
        const float off = 4.24f;   // 3 ft perpendicular -> x - z = 4.24
        Vec3f pts[24];
        int n = 0;
        pts[n++] = v3(0, 0, -off);
        // arc intersection angles (relative to mound center): solve numerically
        float thR = 0;
        for (float th = 0; th < 3.0f; th += 0.002f) {
            float x = 95.0f * fsin(th), z = MOUND_Z + 95.0f * fcos(th);
            if (x - z >= off) { thR = th; break; }
        }
        const int AS = 16;
        for (int i = 0; i <= AS; i++) {
            float th = thR - 2.0f * thR * i / AS;
            pts[n++] = v3(95.0f * fsin(th), 0, MOUND_Z + 95.0f * fcos(th));
        }
        // fan from first point
        int c0 = V(pts[0]);
        for (int i = 1; i + 1 < n; i++) {
            int a = V(pts[i]), b = V(pts[i + 1]);
            triI(c0, a, b, dirt, PF_GROUND, 0, false);
        }
    }
    // 6. infield grass (diamond inset by 3 ft)
    {
        float h = 63.64f - 4.24f;
        Vec3f pts[4] = {v3(0, 0, 63.64f - h), v3(h, 0, 63.64f), v3(0, 0, 63.64f + h), v3(-h, 0, 63.64f)};
        groundPoly(pts, 4, grassA);
    }
    // 7. cutouts and circles
    groundDisc(v3(0, 0, 0.7f), 13.0f, 16, dirt);
    groundDisc(kBasePos[1], 9.0f, 12, dirt, QUALITY_MEDIUM);
    groundDisc(kBasePos[3], 9.0f, 12, dirt, QUALITY_MEDIUM);
    groundDisc(kBasePos[2], 9.0f, 12, dirt, QUALITY_MEDIUM);
    // on-deck circles
    groundDisc(v3(38, 0, -16), 2.6f, 10, chalk, QUALITY_HIGH);
    groundDisc(v3(38, 0, -16), 2.2f, 10, rgb565_scale(dirt, 200), QUALITY_HIGH);
    groundDisc(v3(-38, 0, -16), 2.6f, 10, chalk, QUALITY_HIGH);
    groundDisc(v3(-38, 0, -16), 2.2f, 10, rgb565_scale(dirt, 200), QUALITY_HIGH);
    // 8. mound: low cone (12 lit facets + top)
    {
        const int MS = 12;
        int outerI[MS], innerI[MS];
        for (int i = 0; i < MS; i++) {
            float a = (float)i / MS * 2.0f * PI_F;
            outerI[i] = V(v3(9.0f * fsin(a), 0, MOUND_Z + 9.0f * fcos(a)));
            innerI[i] = V(v3(3.0f * fsin(a), MOUND_HEIGHT, MOUND_Z + 3.0f * fcos(a)));
        }
        for (int i = 0; i < MS; i++) {
            int j = (i + 1) % MS;
            float a = ((float)i + 0.5f) / MS * 2.0f * PI_F;
            Vec3f nrm = v3(fsin(a) * 0.8f, 6.0f, fcos(a) * 0.8f);
            quadI(outerI[i], outerI[j], innerI[j], innerI[i], r_light(rgb565(196, 126, 80), nrm), PF_GROUND, 0, false);
        }
        Vec3f top[MS];
        for (int i = 0; i < MS; i++) {
            float a = (float)i / MS * 2.0f * PI_F;
            top[i] = v3(3.0f * fsin(a), MOUND_HEIGHT, MOUND_Z + 3.0f * fcos(a));
        }
        groundPoly(top, MS, moundDirt);
        // rubber
        Vec3f rub[4] = {v3(-1.0f, MOUND_HEIGHT + 0.01f, MOUND_Z - 0.25f), v3(1.0f, MOUND_HEIGHT + 0.01f, MOUND_Z - 0.25f),
                        v3(1.0f, MOUND_HEIGHT + 0.01f, MOUND_Z + 0.25f), v3(-1.0f, MOUND_HEIGHT + 0.01f, MOUND_Z + 0.25f)};
        groundPoly(rub, 4, chalk);
    }
    // 9. batter's boxes (white outline = white rect + inner dirt rect)
    for (int side = -1; side <= 1; side += 2) {
        float x0 = side * 0.95f, x1 = side * 4.95f;
        if (x0 > x1) { float t = x0; x0 = x1; x1 = t; }
        groundRect(x0, -2.3f, x1, 3.7f, chalk);
        groundRect(x0 + 0.25f, -2.05f, x1 - 0.25f, 3.45f, dirt);
    }
    // 10. foul lines
    for (int side = -1; side <= 1; side += 2) {
        float phi = side * 45.0f * DEG2RAD;
        Vec3f e = P(stadium_fence_dist(phi), phi);
        Vec3f perp = v3(0.24f, 0, -0.24f * side);
        if (side < 0) perp = v3(0.24f, 0, 0.24f);
        Vec3f pts[4] = {v3sub(v3(0, 0, 0), perp), v3add(v3(0, 0, 0), perp), v3add(e, perp), v3sub(e, perp)};
        groundPoly(pts, 4, chalk);
    }
    // 11. home plate
    {
        Vec3f pts[5] = {v3(0, 0.01f, 0), v3(0.708f, 0.01f, 0.708f), v3(0.708f, 0.01f, 1.417f), v3(-0.708f, 0.01f, 1.417f),
                        v3(-0.708f, 0.01f, 0.708f)};
        groundPoly(pts, 5, chalk);
    }
    // 12. base bags (15-inch squares, rotated 45 degrees so they sit square to the baselines)
    for (int b = 1; b <= 3; b++) {
        Vec3f c = kBasePos[b];
        float h = 0.88f;
        Vec3f pts[4] = {v3(c.x, 0.02f, c.z - h), v3(c.x + h, 0.02f, c.z), v3(c.x, 0.02f, c.z + h), v3(c.x - h, 0.02f, c.z)};
        groundPoly(pts, 4, rgb565(250, 250, 250));
    }
    mesh_end(0);
    s_groundMesh = s_nm - 1;
}

static void build_structures(void) {
    s_firstStructMesh = s_nm;
    const uint16_t wallPad = rgb565(28, 92, 66);
    const uint16_t sidePad = rgb565(32, 64, 136);
    const uint16_t yellow = rgb565(246, 206, 40);
    const uint16_t concrete = rgb565(160, 158, 164);
    const uint16_t darkConcrete = rgb565(96, 96, 104);
    const uint16_t eye = rgb565(24, 70, 44);

    // --- outfield wall + bleachers, in 4 chunks ---
    for (int chunk = 0; chunk < 4; chunk++) {
        mesh_begin();
        int s0 = chunk * ARC_SEGS / 4, s1 = (chunk + 1) * ARC_SEGS / 4;
        for (int i = s0; i < s1; i++) {
            float p0 = (-45.0f + 90.0f * i / ARC_SEGS) * DEG2RAD, p1 = (-45.0f + 90.0f * (i + 1) / ARC_SEGS) * DEG2RAD;
            float r0 = stadium_fence_dist(p0), r1 = stadium_fence_dist(p1);
            Vec3f a = P(r0, p0), b = P(r1, p1);
            Vec3f at = v3add(a, v3(0, FENCE_HEIGHT, 0)), bt = v3add(b, v3(0, FENCE_HEIGHT, 0));
            Vec3f as = v3add(a, v3(0, FENCE_HEIGHT - 0.8f, 0)), bs = v3add(b, v3(0, FENCE_HEIGHT - 0.8f, 0));
            quadP(as, bs, b, a, wallPad);           // padded wall face
            quadP(at, bt, bs, as, yellow);          // yellow home-run line
            // wall cap
            Vec3f ao = P(r0 + 2, p0, FENCE_HEIGHT), bo = P(r1 + 2, p1, FENCE_HEIGHT);
            quadP(ao, bo, bt, at, darkConcrete);
            bool batterEye = (p0 > -5.0f * DEG2RAD && p1 < 5.5f * DEG2RAD) || (i == ARC_SEGS / 2 - 1) || (i == ARC_SEGS / 2);
            if (batterEye) continue;
            // bleachers: two textured strips rising outward
            float u0 = r0 * p0 * 2.0f, u1 = r1 * p1 * 2.0f;
            Vec3f f0 = P(r0 + 2, p0, FENCE_HEIGHT), f1 = P(r1 + 2, p1, FENCE_HEIGHT);
            Vec3f m0 = P(r0 + 26, p0, FENCE_HEIGHT + 14), m1 = P(r1 + 26, p1, FENCE_HEIGHT + 14);
            Vec3f t0 = P(r0 + 50, p0, FENCE_HEIGHT + 28), t1 = P(r1 + 50, p1, FENCE_HEIGHT + 28);
            MeshPoly *q = quadP(m0, m1, f1, f0, concrete, PF_TEXTURED);
            if (q) {
                q->tex = TEX_CROWD_A;
                int16_t uv[4][2] = {{(int16_t)u0, 0}, {(int16_t)u1, 0}, {(int16_t)u1, 72}, {(int16_t)u0, 72}};
                memcpy(q->uv, uv, sizeof(uv));
            }
            q = quadP(t0, t1, m1, m0, concrete, PF_TEXTURED);
            if (q) {
                q->tex = TEX_CROWD_A;
                int16_t uv[4][2] = {{(int16_t)u0, 0}, {(int16_t)u1, 0}, {(int16_t)u1, 72}, {(int16_t)u0, 72}};
                memcpy(q->uv, uv, sizeof(uv));
            }
            // back rim
            Vec3f t0h = v3add(t0, v3(0, 6, 0)), t1h = v3add(t1, v3(0, 6, 0));
            quadP(t0h, t1h, t1, t0, darkConcrete);
        }
        mesh_end(0);
    }
    // batter's eye block
    mesh_begin();
    boxMesh(v3(0, 16, 414), 30, 16, 6, 0, eye, 0, darkConcrete);
    mesh_end(0);

    // foul poles
    mesh_begin();
    for (int side = -1; side <= 1; side += 2) {
        Vec3f p = P(330.5f, side * 45.0f * DEG2RAD);
        boxMesh(v3(p.x, 36, p.z), 0.6f, 36, 0.6f, 0, yellow);
        boxMesh(v3(p.x + side * 1.8f, 30, p.z - 1.0f), 1.2f, 26, 0.1f, side * 45.0f * DEG2RAD, yellow);
    }
    mesh_end(0);

    // corner blocks between the bleachers and side stands
    mesh_begin();
    for (int side = -1; side <= 1; side += 2) {
        boxMesh(v3(side * 296.0f, 22, 236.0f), 28, 22, 34, side * -45.0f * DEG2RAD, concrete, 0, darkConcrete);
    }
    mesh_end(0);

    // --- side & backstop walls + double-deck stands, chunked ---
    Vec3f nrm[SIDE_PTS];
    float ulen[SIDE_PTS];
    ulen[0] = 0;
    for (int i = 0; i < SIDE_PTS; i++) nrm[i] = outward_normal(s_side, SIDE_PTS, i);
    for (int i = 1; i < SIDE_PTS; i++) ulen[i] = ulen[i - 1] + v3len2d(v3sub(s_side[i], s_side[i - 1]));
    const float WALL_H = 6.0f;
    int chunkStart = 0;
    while (chunkStart < SIDE_PTS - 1) {
        int chunkEnd = chunkStart + 4;
        if (chunkEnd > SIDE_PTS - 1) chunkEnd = SIDE_PTS - 1;
        mesh_begin();
        for (int i = chunkStart; i < chunkEnd; i++) {
            Vec3f a = s_side[i], b = s_side[i + 1];
            Vec3f na = nrm[i], nb = nrm[i + 1];
            Vec3f at = v3add(a, v3(0, WALL_H, 0)), bt = v3add(b, v3(0, WALL_H, 0));
            quadP(at, bt, b, a, sidePad);
            // lower deck
            auto off = [&](Vec3f base, Vec3f n, float d, float y) { return v3add(v3add(base, v3scale(n, d)), v3(0, y, 0)); };
            Vec3f l0a = off(a, na, 2, WALL_H), l0b = off(b, nb, 2, WALL_H);
            Vec3f l1a = off(a, na, 30, WALL_H + 15), l1b = off(b, nb, 30, WALL_H + 15);
            Vec3f l2a = off(a, na, 56, WALL_H + 29), l2b = off(b, nb, 56, WALL_H + 29);
            quadP(off(a, na, 2, WALL_H), off(b, nb, 2, WALL_H), bt, at, darkConcrete);
            int16_t u0 = (int16_t)(ulen[i] * 2.0f), u1 = (int16_t)(ulen[i + 1] * 2.0f);
            MeshPoly *q = quadP(l1a, l1b, l0b, l0a, concrete, PF_TEXTURED);
            if (q) {
                q->tex = TEX_CROWD_B;
                int16_t uv[4][2] = {{u0, 0}, {u1, 0}, {u1, 80}, {u0, 80}};
                memcpy(q->uv, uv, sizeof(uv));
            }
            q = quadP(l2a, l2b, l1b, l1a, concrete, PF_TEXTURED);
            if (q) {
                q->tex = TEX_CROWD_B;
                int16_t uv[4][2] = {{u0, 0}, {u1, 0}, {u1, 80}, {u0, 80}};
                memcpy(q->uv, uv, sizeof(uv));
            }
            // upper deck facade + seats
            Vec3f fa0 = off(a, na, 46, WALL_H + 34), fb0 = off(b, nb, 46, WALL_H + 34);
            Vec3f fa1 = off(a, na, 46, WALL_H + 42), fb1 = off(b, nb, 46, WALL_H + 42);
            quadP(fa1, fb1, fb0, fa0, rgb565(200, 200, 206));
            Vec3f ua2 = off(a, na, 96, WALL_H + 76), ub2 = off(b, nb, 96, WALL_H + 76);
            q = quadP(ua2, ub2, fb1, fa1, concrete, PF_TEXTURED);
            if (q) {
                q->tex = TEX_CROWD_A;
                int16_t uv[4][2] = {{u0, 0}, {u1, 0}, {u1, 120}, {u0, 120}};
                memcpy(q->uv, uv, sizeof(uv));
            }
            // underside of upper deck (visible from the field)
            quadP(fa0, fb0, off(b, nb, 60, WALL_H + 34), off(a, na, 60, WALL_H + 34), darkConcrete, PF_DOUBLE);
            // back rim
            quadP(v3add(ua2, v3(0, 7, 0)), v3add(ub2, v3(0, 7, 0)), ub2, ua2, darkConcrete);
            // roof over the upper deck behind home plate
            if (i >= 7 && i < 15) {
                Vec3f ra = off(a, na, 70, WALL_H + 96), rb = off(b, nb, 70, WALL_H + 96);
                Vec3f rc = off(b, nb, 110, WALL_H + 92), rd = off(a, na, 110, WALL_H + 92);
                quadP(rd, rc, rb, ra, rgb565(210, 210, 216), PF_DOUBLE, QUALITY_MEDIUM);
            }
        }
        mesh_end(0);
        chunkStart = chunkEnd;
    }

    // dugouts (first & third base side)
    for (int side = -1; side <= 1; side += 2) {
        mesh_begin();
        Vec3f center = v3(side * 106.0f, 0, 21.2f);
        float yaw = -side * 45.0f * DEG2RAD;  // long axis along the side wall
        Vec3f inward = v3(-side * 0.7071f, 0, 0.7071f);
        Vec3f c = v3add(center, v3scale(inward, 3.0f));
        // roof slab
        boxMesh(v3(c.x, 6.6f, c.z), 26, 0.5f, 4.5f, yaw, side < 0 ? rgb565(180, 40, 40) : rgb565(40, 60, 170));
        // dark opening (front face)
        Vec3f along = v3(side * 0.7071f, 0, 0.7071f);
        Vec3f f = v3add(center, v3scale(inward, 6.5f));
        Vec3f p0 = v3add(f, v3scale(along, -25)), p1 = v3add(f, v3scale(along, 25));
        if (side > 0) { Vec3f t = p0; p0 = p1; p1 = t; }
        quadP(v3add(p0, v3(0, 6.1f, 0)), v3add(p1, v3(0, 6.1f, 0)), v3add(p1, v3(0, 2.5f, 0)), v3add(p0, v3(0, 2.5f, 0)),
              rgb565(20, 20, 24), PF_DOUBLE, 0, false);
        quadP(v3add(p0, v3(0, 2.5f, 0)), v3add(p1, v3(0, 2.5f, 0)), p1, p0, sidePad, PF_DOUBLE);
        mesh_end(0);
    }

    // light towers
    static const float towers[6][2] = {{-290, 40}, {290, 40}, {-200, 470}, {200, 470}, {-110, -120}, {110, -120}};
    for (int t = 0; t < 6; t++) {
        mesh_begin();
        float x = towers[t][0], z = towers[t][1];
        boxMesh(v3(x, 70, z), 1.6f, 70, 1.6f, 0, rgb565(120, 120, 130));
        float yaw = fatan2(-x, 130.0f - z);
        boxMesh(v3(x, 146, z), 16, 7, 2, yaw, rgb565(70, 70, 80), 0, rgb565(70, 70, 80));
        // lamp faces toward the field
        float s = fsin(yaw), co = fcos(yaw);
        Vec3f fwd = v3(s, 0, co), right = v3(co, 0, -s);
        Vec3f fc = v3(x + fwd.x * 2.2f, 146, z + fwd.z * 2.2f);
        Vec3f a0 = v3add(fc, v3add(v3scale(right, 15), v3(0, 6, 0)));
        Vec3f a1 = v3add(fc, v3add(v3scale(right, -15), v3(0, 6, 0)));
        Vec3f a2 = v3add(fc, v3add(v3scale(right, -15), v3(0, -6, 0)));
        Vec3f a3 = v3add(fc, v3add(v3scale(right, 15), v3(0, -6, 0)));
        quadP(a1, a0, a3, a2, rgb565(255, 250, 210), PF_DOUBLE | PF_NOFOG, 0, false);
        mesh_end(0);
    }

    // scoreboard (right-center, above the bleachers)
    mesh_begin();
    {
        float phi = 24.0f * DEG2RAD;
        Vec3f base = P(stadium_fence_dist(phi) + 70.0f, phi);
        float yaw = phi + PI_F;   // faces home plate
        boxMesh(v3(base.x, 30, base.z), 2, 30, 2, 0, darkConcrete);
        boxMesh(v3(base.x, 78, base.z), 46, 22, 3, yaw, rgb565(36, 36, 44), 0, rgb565(36, 36, 44));
        float s = fsin(yaw), co = fcos(yaw);
        Vec3f fwd = v3(s, 0, co), right = v3(co, 0, -s);
        Vec3f fc = v3add(v3(base.x, 78, base.z), v3scale(fwd, 3.2f));
        Vec3f q0 = v3add(fc, v3add(v3scale(right, -42), v3(0, 19, 0)));
        Vec3f q1 = v3add(fc, v3add(v3scale(right, 42), v3(0, 19, 0)));
        Vec3f q2 = v3add(fc, v3add(v3scale(right, 42), v3(0, -19, 0)));
        Vec3f q3 = v3add(fc, v3add(v3scale(right, -42), v3(0, -19, 0)));
        // right vector points to the viewer's left when facing the board; order so the face is front-facing
        MeshPoly *q = quadP(q1, q0, q3, q2, rgb565(20, 20, 20), PF_TEXTURED | PF_NOFOG, 0, false);
        if (q) {
            q->tex = TEX_BOARD;
            int16_t uv[4][2] = {{0, 0}, {128, 0}, {128, 32}, {0, 32}};
            memcpy(q->uv, uv, sizeof(uv));
        }
        // title strip
        Vec3f t0 = v3add(fc, v3add(v3scale(right, -46), v3(0, 25, 0)));
        Vec3f t1 = v3add(fc, v3add(v3scale(right, 46), v3(0, 25, 0)));
        Vec3f t2 = v3add(fc, v3add(v3scale(right, 46), v3(0, 21, 0)));
        Vec3f t3 = v3add(fc, v3add(v3scale(right, -46), v3(0, 21, 0)));
        quadP(t1, t0, t3, t2, rgb565(230, 60, 40), PF_DOUBLE, 0, false);
    }
    mesh_end(0);

    // background: skyline buildings (MEDIUM+)
    Rng r;
    rng_seed(&r, 9);
    static const uint8_t bcol[][3] = {{150, 160, 180}, {120, 130, 150}, {180, 170, 150}, {110, 120, 140},
                                      {170, 150, 130}, {140, 150, 140}, {200, 200, 210}};
    for (int g = 0; g < 6; g++) {
        mesh_begin();
        for (int k = 0; k < 4; k++) {
            float phi = (-80.0f + (g * 4 + k) * 6.7f + rng_float(&r) * 3.0f) * DEG2RAD;
            float dist = 850.0f + rng_float(&r) * 500.0f;
            float h = 60.0f + rng_float(&r) * 200.0f;
            float w = 30.0f + rng_float(&r) * 40.0f;
            Vec3f c = P(dist, phi);
            const uint8_t *cc = bcol[rng_range(&r, 7)];
            boxMesh(v3(c.x, h * 0.5f, c.z + 120), w, h * 0.5f, w, phi, rgb565(cc[0], cc[1], cc[2]), 0,
                    rgb565(90, 90, 100));
        }
        mesh_end(QUALITY_MEDIUM);
    }
    // trees ring (MEDIUM+)
    mesh_begin();
    for (int k = 0; k < 22; k++) {
        float phi = (-60.0f + k * 5.7f) * DEG2RAD;
        float dist = 560.0f + rng_float(&r) * 60.0f;
        Vec3f c = v3add(P(dist, phi), v3(0, 0, 40));
        float h = 40 + rng_float(&r) * 25;
        int tip = V(v3(c.x, h + 12, c.z));
        int b0 = V(v3(c.x - 14, 12, c.z - 14)), b1 = V(v3(c.x + 14, 12, c.z - 14));
        int b2 = V(v3(c.x + 14, 12, c.z + 14)), b3 = V(v3(c.x - 14, 12, c.z + 14));
        uint16_t leaf = rgb565(40, 100 + (k * 7) % 40, 50);
        triI(tip, b1, b0, leaf);
        triI(tip, b2, b1, leaf);
        triI(tip, b3, b2, leaf);
        triI(tip, b0, b3, leaf);
        boxMesh(v3(c.x, 6, c.z), 2, 6, 2, 0, rgb565(100, 70, 40));
    }
    mesh_end(QUALITY_MEDIUM);
    // distant mountains (all qualities)
    mesh_begin();
    {
        const int MN = 20;
        int prevBase = -1, first = -1;
        for (int i = 0; i <= MN; i++) {
            float phi = (float)i / MN * 2.0f * PI_F;
            int bi = (i == MN) ? first : V(P(3600.0f, phi, -10));
            if (i == 0) first = bi;
            if (prevBase >= 0) {
                float pm = ((float)i - 0.5f) / MN * 2.0f * PI_F;
                float h = 260.0f + rng_float(&r) * 420.0f;
                int peak = V(P(3500.0f, pm, h));
                uint16_t c = rgb565(84 + (i * 13) % 30, 106 + (i * 7) % 24, 138);
                // faces the origin: order so that it's front-facing from inside
                triI(prevBase, peak, bi, c, PF_DOUBLE, 0, true);
            }
            prevBase = bi;
        }
    }
    mesh_end(0);
}

int stadium_poly_count(void) { return s_np; }

void stadium_build(void) {
    s_nv = s_np = s_nm = 0;
    make_crowd(s_crowdA, rgb565(46, 84, 170), 1234);
    make_crowd(s_crowdB, rgb565(176, 50, 50), 777);
    s_texCrowdA.pixels = s_crowdA; s_texCrowdA.wbits = 5; s_texCrowdA.hbits = 5;
    s_texCrowdA.avg = avg_color(s_crowdA, 1024);
    s_texCrowdB.pixels = s_crowdB; s_texCrowdB.wbits = 5; s_texCrowdB.hbits = 5;
    s_texCrowdB.avg = avg_color(s_crowdB, 1024);
    for (int i = 0; i < 128 * 32; i++) s_board[i] = rgb565(16, 16, 20);
    s_texBoard.pixels = s_board; s_texBoard.wbits = 7; s_texBoard.hbits = 5;
    s_texBoard.avg = rgb565(30, 30, 40);
    r_set_texture(TEX_CROWD_A, &s_texCrowdA);
    r_set_texture(TEX_CROWD_B, &s_texCrowdB);
    r_set_texture(TEX_BOARD, &s_texBoard);

    build_side_polyline();
    build_ground();
    build_structures();
}

void stadium_draw_ground(void) {
    if (s_groundMesh >= 0) r_draw_mesh(&s_meshes[s_groundMesh]);
}

void stadium_draw_structures(void) {
    for (int i = s_firstStructMesh; i < s_nm; i++) r_draw_mesh(&s_meshes[i]);
}
