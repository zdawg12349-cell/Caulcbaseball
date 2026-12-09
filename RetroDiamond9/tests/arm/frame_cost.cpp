// RETRO DIAMOND 9 - frame cost probe (ARM926 build under qemu-arm)
//
// Renders the scenarios a performance report needs (menus, empty stadium,
// batting view, pitch in flight, ball in play/fielding, overview camera, each
// graphics setting) through the real app_render(), and measures the cost of
// simulation steps. Every measured region is bracketed by probe_on()/probe_off();
// probe_scene() starts the next scenario. tools/arm_frame_cost.sh runs this
// under qemu-arm with the in_asm and exec logs on and counts the instructions
// executed between the probe addresses (each executed basic block weighted by
// its instruction count; this matches single-instruction tracing exactly).
//
// The result is an INSTRUCTION COUNT, not a timing: the calculator adds cache
// misses, SDRAM latency and the LCD transfer on top. See PERFORMANCE.md.
#include "engine/rasterizer.h"
#include "engine/renderer.h"
#include "entities/player.h"
#include "entities/stadium.h"
#include "gameplay/game_state.h"
#include "interface/menus.h"
#include "platform/display.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include "system/save.h"
#include <stdio.h>
#include <stdlib.h>

volatile int g_probe;
extern "C" __attribute__((noinline)) void probe_on(void) { g_probe = 1; }
extern "C" __attribute__((noinline)) void probe_off(void) { g_probe = 2; }
extern "C" __attribute__((noinline)) void probe_scene(void) { g_probe = 3; }

static uint16_t s_full[320 * 240];
static int32_t s_fullZ[320 * 240];
static uint16_t s_low[160 * 120];
static int32_t s_lowZ[160 * 120];
static RenderTarget s_rtFull = {s_full, s_fullZ, 320, 240};
static RenderTarget s_rtLow = {s_low, s_lowZ, 160, 120};
static AppFrameInfo s_info = {30, 33.3f, 0};
static int s_scene = 0;

#define FRAMES 3

static void scene(const char *name, int units, const char *unitName) {
    probe_scene();
    printf("scenario %d|%s|%d|%s\n", s_scene++, name, units, unitName);
}

static void measure_frames(const char *name, int quality, int lowRes) {
    g_settings.quality = (uint8_t)quality;
    g_settings.lowRes = (uint8_t)lowRes;
    r_set_quality(quality);
    char buf[96];
    snprintf(buf, sizeof(buf), "%s (%s%s)", name, quality == 0 ? "LOW" : quality == 1 ? "MEDIUM" : "HIGH",
             lowRes ? ", low-res" : "");
    scene(buf, FRAMES, "frame");
    for (int f = 0; f < FRAMES; f++) {
        probe_on();
        app_render(&s_rtFull, &s_rtLow, &s_info);
        probe_off();
    }
#ifdef FRAME_COST_HOST
    // host check build: show what each scenario renders (see tools/arm_frame_cost.sh)
    char path[64];
    snprintf(path, sizeof(path), "build/armcost/scene%02d.ppm", s_scene - 1);
    display_save_ppm(s_full, path);
    printf("    polys %u, pixels %u, meshes drawn %u, culled %u\n", (unsigned)g_rastStats.polys,
           (unsigned)g_rastStats.pixels, (unsigned)g_renderStats.meshesDrawn, (unsigned)g_renderStats.meshesCulled);
#endif
}

static void measure_steps(const char *name, int n) {
    scene(name, n, "sim step");
    for (int i = 0; i < n; i++) {
        probe_on();
        app_step(1.0f / 60.0f);
        probe_off();
    }
}

template <typename F> static bool advance_until(F cond, int maxSteps) {
    for (int i = 0; i < maxSteps; i++) {
        if (cond()) return true;
        app_step(1.0f / 60.0f);
    }
    return cond();
}

int main(int argc, char **argv) {
    plat_init(0, 0);
    input_init();
    r_init();
    stadium_build();
    player_model_init();
    settings_defaults(&g_settings);

    // menus over the empty-stadium flyover
    app_goto(SCR_TITLE);
    for (int i = 0; i < 30; i++) app_step(1.0f / 60.0f);
    measure_frames("title screen, empty stadium flyover", 1, 0);
    app_goto(SCR_MAIN);
    measure_frames("main menu", 1, 0);

    // CPU vs CPU game
    app_start_demo_game(1);
    app_goto(SCR_GAME);
    // a pre-pitch moment with the camera settled behind the plate (after a ball in
    // play it is still flying back from the field for a while)
    advance_until([] {
        return g.phase == PH_PREPITCH && g.phaseTime > 0.5f && v3len(v3sub(g.cam.curPos, g.cam.pos)) < 0.5f &&
               v3len(v3sub(g.cam.curTarget, g.cam.target)) < 0.5f;
    }, 60 * 120);
    for (int q = 0; q <= 2; q++) measure_frames("batting view, pre-pitch", q, 0);
    measure_frames("batting view, pre-pitch", 1, 1);
    measure_frames("batting view, pre-pitch", 0, 1);
    advance_until([] { return g.phase == PH_PITCH && g.phaseTime > 0.15f; }, 60 * 30);
    measure_frames("pitch in flight", 1, 0);
    measure_steps("simulation during a pitch", 10);
    bool live = false;
    for (int tries = 0; tries < 30 && !live; tries++) {
        live = advance_until([] { return g.phase == PH_LIVE && g.playTime > 0.9f; }, 60 * 20);
    }
    if (live) {
        for (int q = 0; q <= 2; q++) measure_frames("ball in play, fielding camera", q, 0);
        measure_frames("ball in play, fielding camera", 1, 1);
        measure_steps("simulation during live play (fielding AI, runners)", 30);
    }
    g.camMode = CAM_OVERVIEW;
    for (int i = 0; i < 90; i++) app_step(1.0f / 60.0f);
    measure_frames("overview camera, full field", 1, 0);
    measure_frames("overview camera, full field", 2, 0);
    probe_scene();
    printf("done live=%d\n", live ? 1 : 0);
    return 0;
}
