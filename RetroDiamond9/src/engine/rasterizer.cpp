// RETRO DIAMOND 9 - rasterizer.cpp
// Scanline converter: edges are walked into per-row [left,right) span tables,
// then each span is filled. Depth and texture coordinates are interpolated with
// screen-space plane equations computed once per polygon (64-bit setup, 32-bit
// inner loops). Pixel centers are sampled at (x+0.5, y+0.5).
#include "rasterizer.h"
#include "fastdiv.h"
#include <string.h>

RastStats g_rastStats;

static const RenderTarget *s_target = 0;
static int32_t s_left[RAST_MAX_H];
static int32_t s_right[RAST_MAX_H];

void rast_set_target(const RenderTarget *t) { s_target = t; }
const RenderTarget *rast_target(void) { return s_target; }

uint16_t rgb565_lerp(uint16_t a, uint16_t b, int t) {
    if (t <= 0) return a;
    if (t >= 256) return b;
    int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
    int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
    int r = ar + (((br - ar) * t) >> 8);
    int g = ag + (((bg - ag) * t) >> 8);
    int bl = ab + (((bb - ab) * t) >> 8);
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

uint16_t rgb565_scale(uint16_t c, int k) {
    int r = ((c >> 11) * k) >> 8, g = (((c >> 5) & 63) * k) >> 8, b = ((c & 31) * k) >> 8;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

// ---- span fillers -----------------------------------------------------------
static inline void span_flat(uint16_t *p, int n, uint16_t c) {
    if (n <= 0) return;
    if (((uintptr_t)p & 2) != 0) { *p++ = c; n--; }
    uint32_t c2 = (uint32_t)c | ((uint32_t)c << 16);
    uint32_t *q = (uint32_t *)p;
    while (n >= 8) {
        q[0] = c2; q[1] = c2; q[2] = c2; q[3] = c2;
        q += 4;
        n -= 8;
    }
    while (n >= 2) { *q++ = c2; n -= 2; }
    if (n) *(uint16_t *)q = c;
}

static inline void span_flat_depth(uint16_t *p, int32_t *z, int n, uint16_t c, int32_t d, int32_t dd, int write) {
    if (write) {
        while (n-- > 0) {
            if (d > *z) { *z = d; *p = c; }
            p++; z++; d += dd;
        }
    } else {
        while (n-- > 0) {
            if (d > *z) *p = c;
            p++; z++; d += dd;
        }
    }
}

static inline void span_tex_depth(uint16_t *p, int32_t *z, int n, const Texture *t, int32_t d, int32_t dd,
                                  int32_t u, int32_t du, int32_t v, int32_t dv) {
    const uint16_t *px = t->pixels;
    const int wb = t->wbits;
    const uint32_t um = (1u << wb) - 1, vm = (1u << t->hbits) - 1;
    while (n-- > 0) {
        if (d > *z) {
            *z = d;
            *p = px[(((uint32_t)(v >> 16) & vm) << wb) | ((uint32_t)(u >> 16) & um)];
        }
        p++; z++; d += dd; u += du; v += dv;
    }
}

static inline void span_tex(uint16_t *p, int n, const Texture *t, int32_t u, int32_t du, int32_t v, int32_t dv) {
    const uint16_t *px = t->pixels;
    const int wb = t->wbits;
    const uint32_t um = (1u << wb) - 1, vm = (1u << t->hbits) - 1;
    while (n-- > 0) {
        *p++ = px[(((uint32_t)(v >> 16) & vm) << wb) | ((uint32_t)(u >> 16) & um)];
        u += du; v += dv;
    }
}

// Plane gradient for a quantity over the polygon (q values at 3 verts), returns per-pixel step
struct Plane {
    int64_t a, b;   // per pixel in x / y (same units as q)
};

static inline int32_t clamp32(int64_t v) {
    if (v > 0x7FFFFFFFLL) return 0x7FFFFFFF;
    if (v < -0x7FFFFFFFLL) return -0x7FFFFFFF;
    return (int32_t)v;
}

void rast_polygon(const SVert *v, int n, uint16_t color, int flags, const Texture *tex) {
    const RenderTarget *rt = s_target;
    if (!rt || n < 3) return;
    const int W = rt->w, H = rt->h;

    // Vertical extent
    int32_t ymin = v[0].y, ymax = v[0].y;
    int32_t xmin = v[0].x, xmax = v[0].x;
    for (int i = 1; i < n; i++) {
        if (v[i].y < ymin) ymin = v[i].y;
        if (v[i].y > ymax) ymax = v[i].y;
        if (v[i].x < xmin) xmin = v[i].x;
        if (v[i].x > xmax) xmax = v[i].x;
    }
    int iy0 = (ymin + 0x7FFF) >> 16;
    int iy1 = (ymax + 0x7FFF) >> 16;
    if (iy0 < 0) iy0 = 0;
    if (iy1 > H) iy1 = H;
    if (iy0 >= iy1) return;
    if (((xmax + 0x7FFF) >> 16) <= 0 || ((xmin + 0x7FFF) >> 16) >= W) return;

    for (int y = iy0; y < iy1; y++) { s_left[y] = 0x7FFFFFFF; s_right[y] = -0x7FFFFFFF; }

    // Walk edges
    for (int i = 0; i < n; i++) {
        const SVert *a = &v[i];
        const SVert *b = &v[(i + 1 == n) ? 0 : i + 1];
        if (a->y == b->y) continue;
        if (a->y > b->y) { const SVert *t = a; a = b; b = t; }
        int ey0 = (a->y + 0x7FFF) >> 16;
        int ey1 = (b->y + 0x7FFF) >> 16;
        if (ey0 < iy0) ey0 = iy0;
        if (ey1 > iy1) ey1 = iy1;
        if (ey0 >= ey1) continue;
        int32_t slope = (int32_t)rd9_div64((int64_t)(b->x - a->x) << 16, b->y - a->y);
        int32_t x = a->x + (int32_t)(((int64_t)slope * (((int32_t)ey0 << 16) + 0x8000 - a->y)) >> 16);
        for (int y = ey0; y < ey1; y++) {
            if (x < s_left[y]) s_left[y] = x;
            if (x > s_right[y]) s_right[y] = x;
            x += slope;
        }
    }

    const bool depthTest = (flags & RAST_DEPTH_TEST) && rt->depth;
    const bool textured = (flags & RAST_TEXTURED) && tex;

    // Plane setup (depth / texture) from the 3 vertices spanning the largest area
    Plane pd = {0, 0}, pu = {0, 0}, pv = {0, 0};
    int32_t X0 = v[0].x >> 12, Y0 = v[0].y >> 12;
    if (depthTest || textured) {
        int best = 1;
        int64_t bestDet = 0;
        for (int i = 1; i + 1 < n; i++) {
            int64_t dX1 = (v[i].x >> 12) - X0, dY1 = (v[i].y >> 12) - Y0;
            int64_t dX2 = (v[i + 1].x >> 12) - X0, dY2 = (v[i + 1].y >> 12) - Y0;
            int64_t det = dX1 * dY2 - dX2 * dY1;
            int64_t ad = det < 0 ? -det : det;
            int64_t ab = bestDet < 0 ? -bestDet : bestDet;
            if (ad > ab) { bestDet = det; best = i; }
        }
        if (bestDet == 0) return;   // degenerate
        const SVert *p1 = &v[best], *p2 = &v[best + 1];
        int64_t dX1 = (p1->x >> 12) - X0, dY1 = (p1->y >> 12) - Y0;
        int64_t dX2 = (p2->x >> 12) - X0, dY2 = (p2->y >> 12) - Y0;
        if (depthTest) {
            int64_t q1 = (int64_t)p1->d - v[0].d, q2 = (int64_t)p2->d - v[0].d;
            pd.a = rd9_div64((q1 * dY2 - q2 * dY1) << 4, bestDet);
            pd.b = rd9_div64((q2 * dX1 - q1 * dX2) << 4, bestDet);
        }
        if (textured) {
            int64_t q1 = (int64_t)p1->u - v[0].u, q2 = (int64_t)p2->u - v[0].u;
            pu.a = rd9_div64((q1 * dY2 - q2 * dY1) << 4, bestDet);
            pu.b = rd9_div64((q2 * dX1 - q1 * dX2) << 4, bestDet);
            q1 = (int64_t)p1->v - v[0].v;
            q2 = (int64_t)p2->v - v[0].v;
            pv.a = rd9_div64((q1 * dY2 - q2 * dY1) << 4, bestDet);
            pv.b = rd9_div64((q2 * dX1 - q1 * dX2) << 4, bestDet);
        }
    }
    const int32_t dda = clamp32(pd.a);
    const int32_t dua = clamp32(pu.a), dva = clamp32(pv.a);
    const bool writeZ = (flags & RAST_DEPTH_WRITE) != 0;

    g_rastStats.polys++;
    for (int y = iy0; y < iy1; y++) {
        int xs = (s_left[y] + 0x7FFF) >> 16;
        int xe = (s_right[y] + 0x7FFF) >> 16;
        if (xs < 0) xs = 0;
        if (xe > W) xe = W;
        int cnt = xe - xs;
        if (cnt <= 0) continue;
        g_rastStats.pixels += cnt;
        uint16_t *row = rt->color + y * W + xs;
        if (!depthTest && !textured) { span_flat(row, cnt, color); continue; }
        int64_t ox = (int64_t)xs * 16 + 8 - X0;
        int64_t oy = (int64_t)y * 16 + 8 - Y0;
        if (depthTest) {
            int32_t d = clamp32((int64_t)v[0].d + ((pd.a * ox + pd.b * oy) >> 4));
            int32_t *zrow = rt->depth + y * W + xs;
            if (textured) {
                int32_t u = (int32_t)((int64_t)v[0].u + ((pu.a * ox + pu.b * oy) >> 4));
                int32_t vv = (int32_t)((int64_t)v[0].v + ((pv.a * ox + pv.b * oy) >> 4));
                span_tex_depth(row, zrow, cnt, tex, d, dda, u, dua, vv, dva);
            } else {
                span_flat_depth(row, zrow, cnt, color, d, dda, writeZ);
            }
        } else {
            int32_t u = (int32_t)((int64_t)v[0].u + ((pu.a * ox + pu.b * oy) >> 4));
            int32_t vv = (int32_t)((int64_t)v[0].v + ((pv.a * ox + pv.b * oy) >> 4));
            span_tex(row, cnt, tex, u, dua, vv, dva);
        }
    }
}

// ---- clears & 2D ------------------------------------------------------------
void rast_clear_color_rows(const uint16_t *rowColors) {
    const RenderTarget *rt = s_target;
    for (int y = 0; y < rt->h; y++) span_flat(rt->color + y * rt->w, rt->w, rowColors[y]);
}

void rast_clear_depth(void) {
    const RenderTarget *rt = s_target;
    if (rt->depth) memset(rt->depth, 0, (size_t)rt->w * rt->h * sizeof(int32_t));
}

static bool clip_rect(int *x, int *y, int *w, int *h) {
    const RenderTarget *rt = s_target;
    if (*x < 0) { *w += *x; *x = 0; }
    if (*y < 0) { *h += *y; *y = 0; }
    if (*x + *w > rt->w) *w = rt->w - *x;
    if (*y + *h > rt->h) *h = rt->h - *y;
    return *w > 0 && *h > 0;
}

void rast_fill_rect(int x, int y, int w, int h, uint16_t c) {
    if (!clip_rect(&x, &y, &w, &h)) return;
    for (int j = 0; j < h; j++) span_flat(s_target->color + (y + j) * s_target->w + x, w, c);
}

void rast_darken_rect(int x, int y, int w, int h) {
    if (!clip_rect(&x, &y, &w, &h)) return;
    for (int j = 0; j < h; j++) {
        uint16_t *p = s_target->color + (y + j) * s_target->w + x;
        for (int i = 0; i < w; i++) p[i] = (uint16_t)((p[i] >> 1) & 0x7BEF);
    }
}

void rast_tint_rect(int x, int y, int w, int h, uint16_t c, int t) {
    if (!clip_rect(&x, &y, &w, &h)) return;
    if (t <= 0) return;
    if (t >= 256) { rast_fill_rect(x, y, w, h, c); return; }
    // same arithmetic as rgb565_lerp(), with the tint color unpacked once
    const int br = c >> 11, bg = (c >> 5) & 63, bb = c & 31;
    for (int j = 0; j < h; j++) {
        uint16_t *p = s_target->color + (y + j) * s_target->w + x;
        for (int i = 0; i < w; i++) {
            const int a = p[i];
            const int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
            p[i] = (uint16_t)(((ar + (((br - ar) * t) >> 8)) << 11) | ((ag + (((bg - ag) * t) >> 8)) << 5) |
                              (ab + (((bb - ab) * t) >> 8)));
        }
    }
}

void rast_hline(int x, int y, int w, uint16_t c) { rast_fill_rect(x, y, w, 1, c); }
void rast_vline(int x, int y, int h, uint16_t c) { rast_fill_rect(x, y, 1, h, c); }
void rast_rect(int x, int y, int w, int h, uint16_t c) {
    rast_hline(x, y, w, c);
    rast_hline(x, y + h - 1, w, c);
    rast_vline(x, y, h, c);
    rast_vline(x + w - 1, y, h, c);
}

void rast_pixel(int x, int y, uint16_t c) {
    const RenderTarget *rt = s_target;
    if ((unsigned)x < (unsigned)rt->w && (unsigned)y < (unsigned)rt->h) rt->color[y * rt->w + x] = c;
}

void rast_line(int x0, int y0, int x1, int y1, uint16_t c) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int guard = 0; guard < 2000; guard++) {
        rast_pixel(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void rast_disc(int cx, int cy, int r, uint16_t c) {
    for (int dy = -r; dy <= r; dy++) {
        int w = 0;
        while ((w + 1) * (w + 1) + dy * dy <= r * r + r) w++;
        rast_fill_rect(cx - w, cy + dy, 2 * w + 1, 1, c);
    }
}

void rast_disc_depth(int cx, int cy, int r, int32_t d, uint16_t c, uint16_t shade) {
    const RenderTarget *rt = s_target;
    if (r < 1) r = 1;
    for (int dy = -r; dy <= r; dy++) {
        int y = cy + dy;
        if ((unsigned)y >= (unsigned)rt->h) continue;
        int w = 0;
        while ((w + 1) * (w + 1) + dy * dy <= r * r + r) w++;
        for (int dx = -w; dx <= w; dx++) {
            int x = cx + dx;
            if ((unsigned)x >= (unsigned)rt->w) continue;
            int idx = y * rt->w + x;
            if (rt->depth) {
                if (d <= rt->depth[idx]) continue;
                rt->depth[idx] = d;
            }
            rt->color[idx] = (dx + dy > r / 2 && r >= 2) ? shade : c;
        }
    }
}

void rast_upscale2x(const RenderTarget *src, RenderTarget *dst) {
    for (int y = 0; y < src->h; y++) {
        const uint16_t *s = src->color + y * src->w;
        uint32_t *d0 = (uint32_t *)(dst->color + (2 * y) * dst->w);
        for (int x = 0; x < src->w; x++) {
            uint32_t p = s[x];
            d0[x] = p | (p << 16);
        }
        memcpy(dst->color + (2 * y + 1) * dst->w, d0, (size_t)dst->w * 2);
    }
}
