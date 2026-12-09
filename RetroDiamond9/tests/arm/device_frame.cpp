// RETRO DIAMOND 9 - whole-frame probe for the CX II timing model
//
// Runs the game's real per-frame work as the calculator's main loop does it
// (src/main.cpp run_game_loop): two 60 Hz simulation steps, app_render(), and
// the LCD transfer, which on the CX II is Ndless's lcd_blit() = a memcpy of the
// 320x240 RGB565 frame into the LCD controller's framebuffer in SDRAM. It covers
// the same scenarios as frame_cost.cpp.
//
// Built for the ARM926EJ-S (soft float, -O2) and run by tools/nspire_cycle_sim,
// which charges every instruction ARM926EJ-S pipeline timings and passes every
// instruction fetch and data access through models of the CX II's 16 KB
// instruction cache, 8 KB data cache, write buffer and SDRAM.
// sim_mark() tells the simulator what is happening: it hooks the function's
// address and reads its two arguments.
//
// The result is a MODEL ESTIMATE, not a measurement. See PERFORMANCE.md.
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
#include <string.h>

enum { MARK_DETAIL = 1, MARK_SCENE = 2, MARK_REGION = 3, MARK_FRAME = 4, MARK_DONE = 5 };
enum { REG_NONE = 0, REG_STEP = 1, REG_RENDER = 2, REG_LCD = 3 };

volatile int g_mark;
extern "C" __attribute__((noinline)) void sim_mark(int kind, int arg) { g_mark = kind * 256 + arg; }

static uint16_t s_full[320 * 240];
static int32_t s_fullZ[320 * 240];
static uint16_t s_low[160 * 120];
static int32_t s_lowZ[160 * 120];
// the LCD controller's framebuffer (Ndless allocates it from the OS heap in SDRAM)
static uint16_t s_lcd[320 * 240] __attribute__((aligned(32)));
static RenderTarget s_rtFull = {s_full, s_fullZ, 320, 240};
static RenderTarget s_rtLow = {s_low, s_lowZ, 160, 120};
static AppFrameInfo s_info = {30, 33.3f, 0};
static int s_scene = 0;

#define WARM_FRAMES 3
#define FRAMES 6

// Ndless lcd_blit() for SCR_320x240_565 on a CX II (ndless/src/resources/syscalls.c,
// lcd_blit_simple_565): the LCD is remapped to 320x240 at startup, so it is a memcpy.
static void lcd_blit_cx2(const uint16_t *frame) { memcpy(s_lcd, frame, sizeof(s_lcd)); }
// HW-W CX (240x320 panel) path, for comparison: a rotating copy.
static void lcd_blit_rotated(const uint16_t *frame) {
    const uint16_t *in = frame;
    for (int col = 0; col < 240; ++col) {
        uint16_t *outcol = s_lcd + col;
        for (int row = 0; row < 320; ++row, outcol += 240) *outcol = *in++;
    }
}

static void one_frame(bool rotated) {
    sim_mark(MARK_REGION, REG_STEP);
    for (int s = 0; s < 2; s++) {
        input_poll();
        app_step(1.0f / 60.0f);
        input_end_step();
    }
    sim_mark(MARK_REGION, REG_RENDER);
    app_render(&s_rtFull, &s_rtLow, &s_info);
    sim_mark(MARK_REGION, REG_LCD);
    if (rotated) lcd_blit_rotated(s_full);
    else lcd_blit_cx2(s_full);
    sim_mark(MARK_REGION, REG_NONE);
    sim_mark(MARK_FRAME, 0);
}

static void measure(const char *name, int quality, int lowRes, bool rotated = false) {
    g_settings.quality = (uint8_t)quality;
    g_settings.lowRes = (uint8_t)lowRes;
    r_set_quality(quality);
    printf("scenario %d|%s (%s%s)%s\n", s_scene, name, quality == 0 ? "LOW" : quality == 1 ? "MEDIUM" : "HIGH",
           lowRes ? ", low-res" : "", rotated ? " [rotated blit]" : "");
    // detailed timing on, a few frames to warm the caches the way the previous
    // frames of play would, then the measured frames
    sim_mark(MARK_DETAIL, 1);
    for (int f = 0; f < WARM_FRAMES; f++) one_frame(rotated);
    sim_mark(MARK_SCENE, s_scene);
    for (int f = 0; f < FRAMES; f++) one_frame(rotated);
    sim_mark(MARK_SCENE, 255);
    sim_mark(MARK_DETAIL, 0);
    s_scene++;
}

template <typename F> static bool advance_until(F cond, int maxSteps) {
    for (int i = 0; i < maxSteps; i++) {
        if (cond()) return true;
        app_step(1.0f / 60.0f);
    }
    return cond();
}

int main(void) {
    plat_init(0, 0);
    input_init();
    r_init();
    stadium_build();
    player_model_init();
    settings_defaults(&g_settings);

    app_goto(SCR_TITLE);
    for (int i = 0; i < 30; i++) app_step(1.0f / 60.0f);
    measure("title screen, empty stadium flyover", 1, 0);
    app_goto(SCR_MAIN);
    measure("main menu", 1, 0);

    app_start_demo_game(1);
    app_goto(SCR_GAME);
    // each scenario starts from the same settled pre-pitch moment as frame_cost.cpp
    auto settle = [] {
        advance_until([] {
            return g.phase == PH_PREPITCH && g.phaseTime > 0.5f && v3len(v3sub(g.cam.curPos, g.cam.pos)) < 0.5f &&
                   v3len(v3sub(g.cam.curTarget, g.cam.target)) < 0.5f;
        }, 60 * 120);
    };
    // the batting view: 9 frames = 18 steps = 0.3 s, still before the windup ends
    int q[5][2] = {{0, 0}, {1, 0}, {2, 0}, {1, 1}, {0, 1}};
    for (int k = 0; k < 5; k++) {
        settle();
        measure("batting view", q[k][0], q[k][1]);
    }
    settle();
    measure("batting view", 1, 0, true);
    advance_until([] { return g.phase == PH_PITCH && g.phaseTime > 0.05f; }, 60 * 30);
    measure("pitch in flight", 1, 0);
    // ball in play: start each setting from a fresh ball in play
    int bq[4][2] = {{0, 0}, {1, 0}, {2, 0}, {1, 1}};
    bool live = true;
    for (int k = 0; k < 4 && live; k++) {
        live = false;
        for (int tries = 0; tries < 30 && !live; tries++)
            live = advance_until([] { return g.phase == PH_LIVE && g.playTime > 0.5f && g.playTime < 0.7f; }, 60 * 20);
        if (live) measure("ball in play, play camera", bq[k][0], bq[k][1]);
    }
    g.camMode = CAM_OVERVIEW;
    for (int i = 0; i < 90; i++) app_step(1.0f / 60.0f);
    measure("overview camera, full field", 1, 0);
    measure("overview camera, full field", 2, 0);
    printf("done live=%d\n", live ? 1 : 0);
    sim_mark(MARK_DONE, 0);
    return 0;
}
