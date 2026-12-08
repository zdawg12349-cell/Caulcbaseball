// RETRO DIAMOND 9 - renderer.h
// Fixed-point 3D pipeline: view transform, frustum culling (bounding spheres),
// guard-band + near-plane clipping, perspective projection, back-face culling,
// flat lighting, distance fog. Feeds the scanline rasterizer.
#ifndef RD9_RENDERER_H
#define RD9_RENDERER_H

#include "math3d.h"
#include "rasterizer.h"
#include "camera.h"

enum Quality { QUALITY_LOW = 0, QUALITY_MEDIUM = 1, QUALITY_HIGH = 2 };

enum PolyFlags {
    PF_GROUND = 1,      // drawn without depth test/write, in submission order (field layers)
    PF_TEXTURED = 2,
    PF_DOUBLE = 4,      // no back-face culling
    PF_NOFOG = 8,
    PF_SHADOW = 16,     // ground shadow: darkens what is underneath
};

struct MeshPoly {
    uint16_t v[4];
    uint8_t n;          // 3 or 4
    uint8_t flags;
    uint16_t color;     // pre-lit color
    uint8_t tex;        // texture index when PF_TEXTURED
    uint8_t minQuality; // skipped when quality is below this
    int16_t uv[4][2];   // texel coordinates (when textured)
};

struct Mesh {
    Vec3x *verts;
    int nverts;
    MeshPoly *polys;
    int npolys;
    Vec3x center;
    fx radius;
    uint8_t minQuality;
};

#define R_MAX_TEXTURES 8

struct RenderStats {
    uint32_t meshesDrawn, meshesCulled;
    uint32_t vertsTransformed;
    uint32_t polysSubmitted, polysDrawn, polysClipped;
};
extern RenderStats g_renderStats;

void r_init(void);
void r_set_quality(int q);
int r_quality(void);
void r_set_texture(int slot, const Texture *t);

// Begin a 3D pass into the given target with the camera's smoothed state.
void r_begin(const Camera *cam, const RenderTarget *target);
void r_clear_sky(void);   // gradient sky + depth clear

// Light/shade helpers (world-space sun)
uint16_t r_light(uint16_t base, Vec3f normal);     // ambient + diffuse
uint16_t r_light_q14(uint16_t base, int32_t nx, int32_t ny, int32_t nz);

void r_draw_mesh(const Mesh *m);
// Arbitrary world-space polygon (n <= 8). Color is shaded already.
void r_draw_poly(const Vec3x *w, int n, uint16_t color, int flags);
// Oriented box: world matrix (rotation + center), half extents in feet (16.16).
// colors: base color (lit per face), or per-face list if faceColors != NULL (order +x,-x,+y,-y,+z,-z)
void r_draw_box(const Mat34 *m, fx hx, fx hy, fx hz, uint16_t color, const uint16_t *faceColors);
// The baseball: shaded disc sprite with depth
void r_draw_ball(Vec3f p, float radius);
// Small depth-tested dot (trails, distant markers)
void r_draw_dot(Vec3f p, int size, uint16_t color);

bool r_sphere_visible(Vec3f c, float radius);
// World -> screen. Returns false when behind the camera.
bool r_project(Vec3f p, int *sx, int *sy);
float r_view_depth(Vec3f p);          // view-space z in feet
float r_pixels_per_foot(Vec3f p);     // projected scale at that depth

#endif
