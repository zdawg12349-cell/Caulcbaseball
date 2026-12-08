// RETRO DIAMOND 9 - rasterizer.h
// Integer-only scanline polygon rasterizer for RGB565 targets.
//  * Convex polygons up to RAST_MAX_VERTS vertices (triangles, quads, clipped polys)
//  * Flat color, optional 32-bit 1/z depth test (larger value == closer)
//  * Optional affine texture mapping (power-of-two RGB565 textures)
//  * 2D helpers for the HUD (rect fill, translucent panels, lines, 2x upscale)
#ifndef RD9_RASTERIZER_H
#define RD9_RASTERIZER_H

#include <stdint.h>

#define RAST_MAX_VERTS 12
#define RAST_MAX_H 240
#define RAST_MAX_W 320

struct RenderTarget {
    uint16_t *color;
    int32_t *depth;   // may be NULL for 2D-only targets
    int w, h;
};

// Screen-space vertex. x,y in 16.16 pixels; d = depth in 28.4 (2^30/z_ft); u,v in 16.16 texels
struct SVert {
    int32_t x, y;
    int32_t d;
    int32_t u, v;
};

struct Texture {
    const uint16_t *pixels;
    int wbits, hbits;   // log2 size
    uint16_t avg;       // average color (used when texturing is disabled)
};

enum {
    RAST_DEPTH_TEST = 1,
    RAST_DEPTH_WRITE = 2,
    RAST_TEXTURED = 4,
};

void rast_set_target(const RenderTarget *t);
const RenderTarget *rast_target(void);

// Statistics (reset each frame by the renderer)
struct RastStats {
    uint32_t polys;
    uint32_t pixels;
};
extern RastStats g_rastStats;

void rast_polygon(const SVert *v, int n, uint16_t color, int flags, const Texture *tex);

// ---- 2D helpers -----------------------------------------------------------
static inline uint16_t rgb565(int r, int g, int b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}
uint16_t rgb565_lerp(uint16_t a, uint16_t b, int t256);  // t256: 0 => a, 256 => b
uint16_t rgb565_scale(uint16_t c, int k256);              // multiply brightness, k256 may exceed 256

void rast_clear_color_rows(const uint16_t *rowColors);   // one color per row (sky gradient)
void rast_clear_depth(void);
void rast_fill_rect(int x, int y, int w, int h, uint16_t c);
void rast_darken_rect(int x, int y, int w, int h);         // 50% darken (translucent panel)
void rast_tint_rect(int x, int y, int w, int h, uint16_t c, int t256);
void rast_hline(int x, int y, int w, uint16_t c);
void rast_vline(int x, int y, int h, uint16_t c);
void rast_rect(int x, int y, int w, int h, uint16_t c);
void rast_pixel(int x, int y, uint16_t c);
void rast_line(int x0, int y0, int x1, int y1, uint16_t c);
void rast_disc(int cx, int cy, int r, uint16_t c);
// Depth-tested filled circle (for the ball). d is in the same units as SVert::d.
void rast_disc_depth(int cx, int cy, int r, int32_t d, uint16_t c, uint16_t shade);
// Nearest-neighbour 2x upscale of src into dst (dst must be 2x src dimensions)
void rast_upscale2x(const RenderTarget *src, RenderTarget *dst);

#endif
