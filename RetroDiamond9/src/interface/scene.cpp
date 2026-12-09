// RETRO DIAMOND 9 - scene.cpp
#include "scene.h"
#include <math.h>
#include "../engine/renderer.h"
#include "../entities/stadium.h"
#include "../entities/baseball.h"
#include "../gameplay/game_state.h"

int scene_lod_bias(void) {
    int q = r_quality();
    return q == QUALITY_HIGH ? -1 : (q == QUALITY_LOW ? 1 : 0);
}

// A player standing between a nearby camera and the plate (the umpire behind the
// batter-view camera) would hide the strike zone: skip drawing him, the usual
// camera-occlusion fade done the cheap way.
static bool occludes_view(const PlayerEntity *p) {
    Vec3f c = g.cam.curPos;
    float dz = p->pos.z - c.z;
    return c.z < -6.0f && dz > 0.0f && dz < 14.0f && fabsf(p->pos.x - c.x) < 5.0f && c.y < 20.0f;
}

void scene_draw_game(const RenderTarget *rt) {
    r_begin(&g.cam, rt);
    r_clear_sky();
    stadium_draw_ground();
    int lod = scene_lod_bias();
    // landing marker (where a fly ball will come down)
    if (g.showLanding && g.phase == PH_LIVE && g.ballState == BS_BATTED) {
        baseball_draw_landing_marker(g.landingMark);
    }
    // shadows
    for (int i = 0; i < NUM_FIELDERS; i++) player_draw_shadow(&g.f[i].ent);
    for (int i = 0; i < MAX_RUNNERS; i++)
        if (g.run[i].state == RS_ACTIVE) player_draw_shadow(&g.run[i].ent);
    if (g.batter.visible) player_draw_shadow(&g.batter);
    bool umpVisible = !occludes_view(&g.umpire);
    if (umpVisible) player_draw_shadow(&g.umpire);
    if (g.ballState != BS_HELD) baseball_draw_shadow(g.ball.pos);
    stadium_draw_structures();
    // players
    for (int i = 0; i < NUM_FIELDERS; i++) player_draw(&g.f[i].ent, lod);
    for (int i = 0; i < MAX_RUNNERS; i++)
        if (g.run[i].state == RS_ACTIVE) player_draw(&g.run[i].ent, lod);
    if (g.batter.visible) player_draw(&g.batter, lod);
    if (umpVisible) player_draw(&g.umpire, lod);
    // ball
    bool showBall = !(g.ballState == BS_DEAD && g.ball.mode == BM_DEAD && g.homeRun == false && g.phase != PH_LIVE);
    if (showBall) baseball_draw(g.ball.pos, g.ballState != BS_HELD);
}

void scene_draw_flyover(const RenderTarget *rt, float t) {
    static Camera cam;
    static bool init = false;
    if (!init) {
        camera_init(&cam);
        init = true;
    }
    float a = t * 0.08f;
    Vec3f pos = v3(fsin(a) * 260.0f, 70.0f + 25.0f * fsin(t * 0.05f), 170.0f - fcos(a) * 260.0f);
    camera_set(&cam, pos, v3(0, 10, 160), 60);
    camera_snap(&cam);
    camera_update(&cam, 0.016f, 1.0f);
    r_begin(&cam, rt);
    r_clear_sky();
    stadium_draw_ground();
    stadium_draw_structures();
}
