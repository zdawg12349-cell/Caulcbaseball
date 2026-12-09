// RETRO DIAMOND 9 - main.cpp
// Program entry. On the calculator: fixed 60 Hz simulation step driven by the
// 32768 Hz hardware timer, decoupled rendering, optional frame cap, real FPS
// measurement and save-on-exit. On the host (make host): a headless driver
// that plays scripted key presses through the very same app code and writes
// PPM screenshots, plus a render-timing harness.
#include "engine/renderer.h"
#include "entities/stadium.h"
#include "entities/player.h"
#include "interface/menus.h"
#include "platform/display.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include "system/save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIM_HZ 60
#define MAX_STEPS_PER_FRAME 4   // below 15 FPS the game slows down instead of spiralling

struct Buffers {
    RenderTarget full, low;
    bool ok;
};

static bool alloc_buffers(Buffers *b) {
    memset(b, 0, sizeof(*b));
    b->full.w = SCREEN_W;
    b->full.h = SCREEN_H;
    b->full.color = (uint16_t *)malloc(SCREEN_W * SCREEN_H * sizeof(uint16_t));
    b->full.depth = (int32_t *)malloc(SCREEN_W * SCREEN_H * sizeof(int32_t));
    b->low.w = SCREEN_W / 2;
    b->low.h = SCREEN_H / 2;
    b->low.color = (uint16_t *)malloc((SCREEN_W / 2) * (SCREEN_H / 2) * sizeof(uint16_t));
    b->low.depth = (int32_t *)malloc((SCREEN_W / 2) * (SCREEN_H / 2) * sizeof(int32_t));
    b->ok = b->full.color && b->full.depth && b->low.color && b->low.depth;
    if (b->ok) {
        memset(b->full.color, 0, SCREEN_W * SCREEN_H * sizeof(uint16_t));
        memset(b->full.depth, 0, SCREEN_W * SCREEN_H * sizeof(int32_t));
    }
    return b->ok;
}

static void free_buffers(Buffers *b) {
    free(b->full.color);
    free(b->full.depth);
    free(b->low.color);
    free(b->low.depth);
    memset(b, 0, sizeof(*b));
}

static void engine_init(void) {
    r_init();
    stadium_build();
    player_model_init();
}

static inline float ticks_to_ms(uint32_t t) { return (float)t * (1000.0f / (float)PLAT_TICK_HZ); }

// ---------------------------------------------------------------------------
// The real game loop (calculator, and host when run without arguments for a
// fixed number of frames)
// ---------------------------------------------------------------------------
static int run_game_loop(Buffers *buf, int maxFrames) {
    AppFrameInfo info = {0, 0, 0};
    uint32_t last = plat_ticks();
    uint32_t acc = 0;                       // in units of 1/(SIM_HZ*TICK_HZ) s
    uint32_t fpsWindowStart = last;
    int fpsFrames = 0;
    uint32_t prevFrameEnd = last;
    int frames = 0;
    const uint32_t stepUnit = PLAT_TICK_HZ;   // acc grows by ticks*SIM_HZ

    while (!app_quit()) {
        input_poll();
        uint32_t now = plat_ticks();
        uint32_t elapsed = now - last;
        last = now;
        if (elapsed > PLAT_TICK_HZ) elapsed = PLAT_TICK_HZ;   // after a long stall, don't fast-forward
        acc += elapsed * SIM_HZ;

        if (acc < stepUnit) {
            // Not yet time for the next simulation step: wait (keeps polling input
            // so key press timestamps stay precise), then try again.
            uint32_t wait = (stepUnit - acc + SIM_HZ - 1) / SIM_HZ;
            plat_idle_until(now + wait, input_poll);
            continue;
        }
        int steps = 0;
        while (acc >= stepUnit && steps < MAX_STEPS_PER_FRAME) {
            app_step(1.0f / SIM_HZ);
            input_end_step();
            acc -= stepUnit;
            steps++;
            if (app_quit()) break;
        }
        if (acc >= stepUnit) acc = 0;   // drop the backlog (game slows down rather than stutters)
        if (app_quit()) break;

        uint32_t r0 = plat_ticks();
        app_render(&buf->full, &buf->low, &info);
        uint32_t r1 = plat_ticks();
        display_present(buf->full.color);

        // frame cap
        int cap = app_frame_cap();
        if (cap > 0) plat_idle_until(prevFrameEnd + PLAT_TICK_HZ / (uint32_t)cap, input_poll);

        uint32_t end = plat_ticks();
        float frameMs = ticks_to_ms(end - prevFrameEnd);
        prevFrameEnd = end;
        info.frameMs = frameMs;
        info.renderMs = ticks_to_ms(r1 - r0);
        app_bench_frame(frameMs, info.renderMs);

        fpsFrames++;
        if (end - fpsWindowStart >= PLAT_TICK_HZ / 2) {
            info.fps = (int)((uint64_t)fpsFrames * PLAT_TICK_HZ / (end - fpsWindowStart));
            fpsFrames = 0;
            fpsWindowStart = end;
        }
        frames++;
        if (maxFrames > 0 && frames >= maxFrames) break;
#ifndef _TINSPIRE
        plat_host_advance(PLAT_TICK_HZ / 60);   // host: virtual clock advances one frame
#endif
    }
    return frames;
}

#ifndef _TINSPIRE
// ---------------------------------------------------------------------------
// Host-only tooling
// ---------------------------------------------------------------------------
#include "gameplay/game_state.h"
#include <time.h>

static Buffers *s_hb;
static const char *s_outDir = "docs/screenshots";
static AppFrameInfo s_hinfo = {60, 16.7f, 0};

static void host_frame(uint32_t mask) {
    input_host_set(mask);
    input_poll();
    app_step(1.0f / SIM_HZ);
    input_end_step();
    plat_host_advance(PLAT_TICK_HZ / SIM_HZ);
}

static void host_wait(int frames) {
    for (int i = 0; i < frames; i++) host_frame(0);
}

static void host_press(int btn, int times = 1) {
    for (int i = 0; i < times; i++) {
        host_frame(BIT(btn));
        host_frame(0);
    }
}

static void host_shot(const char *name) {
    app_render(&s_hb->full, &s_hb->low, &s_hinfo);
    display_present(s_hb->full.color);
    char path[256];
    snprintf(path, sizeof(path), "%s/%s.ppm", s_outDir, name);
    if (display_save_ppm(s_hb->full.color, path)) printf("  wrote %s\n", path);
    else printf("  FAILED to write %s\n", path);
}

// Wait for a condition, stepping frames (bounded)
template <typename F> static bool host_until(F cond, int maxFrames, uint32_t mask = 0) {
    for (int i = 0; i < maxFrames; i++) {
        if (cond()) return true;
        host_frame(mask);
    }
    return cond();
}

// Swing with near-perfect timing through the real input path
static bool host_timed_swing(float earlyBy) {
    if (!host_until([] { return g.phase == PH_PITCH; }, 60 * 12)) return false;
    float when = g.pitch.contactTime - 0.20f - earlyBy;
    host_until([&] { return g.phase != PH_PITCH || g.phaseTime + 1.0f / SIM_HZ >= when; }, 60 * 3);
    host_frame(BIT(BTN_A));
    host_frame(0);
    return true;
}

static int host_screenshots(void) {
    printf("Scripted screenshot run -> %s\n", s_outDir);
    g_settings.showFps = 0;
    host_wait(70);
    host_shot("01_title");
    host_press(BTN_A);
    host_wait(10);
    host_shot("02_main_menu");

    // --- exhibition: user bats for the away team
    host_press(BTN_A);                 // PLAY BALL
    host_press(BTN_DOWN, 2);           // YOU CONTROL
    host_press(BTN_LEFT);              // HOME -> AWAY
    host_press(BTN_DOWN, 2);           // DIFFICULTY
    host_wait(5);
    host_shot("03_team_select");
    host_press(BTN_DOWN);              // PLAY BALL!
    host_press(BTN_A);
    host_until([] { return g.phase == PH_PREPITCH && g.phaseTime > 1.0f; }, 600);
    host_shot("04_batting_view");
    host_until([] { return g.phase == PH_PITCH && g.phaseTime > 0.22f; }, 600);
    host_shot("05_pitch_incoming");
    // Swing at pitches until a ball is put in play
    bool live = false;
    for (int tries = 0; tries < 40 && !live; tries++) {
        host_timed_swing(0.004f);
        live = host_until([] { return g.phase == PH_LIVE; }, 60);
        if (!live) host_until([] { return g.phase == PH_PREPITCH; }, 60 * 8, 0);
    }
    if (live) {
        host_wait(28);
        host_shot("06_ball_in_play");
        host_until([] { return g.phase != PH_LIVE; }, 60 * 20);
        host_wait(20);
        host_shot("07_play_result");
    }
    // overview camera through the real TAB key
    host_until([] { return g.phase == PH_PREPITCH && g.phaseTime > 0.5f; }, 60 * 12);
    host_press(BTN_TAB, 3);
    host_wait(70);
    host_shot("08_overview_camera");
    host_press(BTN_TAB);
    // pause menu + box score
    host_press(BTN_B);
    host_wait(4);
    host_shot("09_pause_menu");
    host_press(BTN_DOWN, 3);
    host_press(BTN_A);
    host_wait(4);
    host_shot("10_box_score");
    host_press(BTN_B);                  // back to pause
    host_press(BTN_B);                  // resume
    // low-res mode in-game
    g_settings.lowRes = 1;
    host_until([] { return g.phase == PH_PREPITCH && g.phaseTime > 1.2f; }, 60 * 15);
    host_shot("11_low_res_mode");
    g_settings.lowRes = 0;
    // graphics quality comparison (same moment, real settings path)
    g_settings.quality = QUALITY_LOW;
    app_apply_settings();
    host_shot("24_graphics_low");
    g_settings.quality = QUALITY_HIGH;
    app_apply_settings();
    host_shot("25_graphics_high");
    g_settings.quality = QUALITY_MEDIUM;
    app_apply_settings();
    // quit to menu
    host_press(BTN_B);
    host_press(BTN_UP);                 // wrap to QUIT TO MENU
    host_press(BTN_A);
    host_wait(5);

    // --- menus
    host_press(BTN_DOWN, 4);            // TEAMS
    host_press(BTN_A);
    host_press(BTN_RIGHT, 2);
    host_wait(5);
    host_shot("12_teams");
    host_press(BTN_B);
    host_press(BTN_DOWN);               // SETTINGS
    host_press(BTN_A);
    host_press(BTN_DOWN, 7);            // GRAPHICS
    host_wait(5);
    host_shot("13_settings");
    host_press(BTN_B);
    host_press(BTN_DOWN, 2);            // CONTROLS
    host_press(BTN_A);
    host_wait(5);
    host_shot("14_controls");
    host_press(BTN_B);

    // --- home run derby
    host_press(BTN_UP, 6);              // HOME RUN DERBY
    host_press(BTN_A);
    host_wait(5);
    host_shot("15_derby_setup");
    host_press(BTN_UP);                 // START (wraps)
    host_press(BTN_A);
    for (int i = 0; i < 6; i++) {
        host_timed_swing(0.0f);
        if (host_until([] { return g.phase == PH_LIVE; }, 40) && i >= 1) {
            host_wait(55);
            host_shot("16_derby_swing");
            break;
        }
        host_until([] { return g.phase == PH_PREPITCH; }, 60 * 10);
    }
    host_until([] { return g.phase == PH_PREPITCH; }, 60 * 12);
    host_press(BTN_B);
    host_press(BTN_UP);
    host_press(BTN_A);                  // quit to menu

    // --- pitching practice: pitch select, aim, meter
    host_wait(5);
    host_press(BTN_DOWN, 2);            // PITCHING PRACTICE (from derby row 1)
    host_press(BTN_A);
    host_press(BTN_UP);                 // START
    host_press(BTN_A);
    host_until([] { return g.phase == PH_PREPITCH && g.phaseTime > 0.6f; }, 600);
    host_press(BTN_2);                  // curveball
    for (int i = 0; i < 10; i++) host_frame(BIT(BTN_DOWN) | BIT(BTN_RIGHT));
    host_shot("17_pitching_aim");
    host_press(BTN_A);                  // start windup + meter
    host_wait(22);
    host_shot("18_pitch_meter");
    host_until([] { return g.phase == PH_PITCH && g.phaseTime > 0.1f; }, 120);
    host_shot("19_pitch_release");
    host_until([] { return g.phase == PH_PREPITCH; }, 60 * 15);
    host_press(BTN_B);
    host_press(BTN_UP);
    host_press(BTN_A);

    // --- a full CPU-vs-CPU game to the final screen (no rendering while simulating)
    host_wait(5);
    host_press(BTN_UP, 3);              // PLAY BALL (from row 3)
    host_press(BTN_A);
    host_press(BTN_DOWN, 2);
    host_press(BTN_RIGHT, 3);           // AWAY -> ... -> NONE (WATCH)
    host_press(BTN_DOWN, 3);
    host_press(BTN_A);
    bool over = host_until([] { return g.phase == PH_GAME_OVER; }, 60 * 60 * 90);
    host_wait(90);
    host_shot("20_game_over");
    if (over) {
        host_press(BTN_A);
        host_wait(4);
        host_shot("21_final_score");
        host_press(BTN_A);
        host_wait(4);
        host_shot("22_final_box_score");
        host_press(BTN_B);
    }
    host_press(BTN_DOWN, 6);            // STATISTICS
    host_press(BTN_A);
    host_wait(4);
    host_shot("23_statistics");
    printf("done (game over reached: %s)\n", over ? "yes" : "NO");
    return over ? 0 : 1;
}

// Host render timing (host CPU only; says nothing about calculator speed)
static int host_render_timing(void) {
    printf("Host render timing (NOT calculator performance)\n");
    for (int q = 0; q <= 2; q++) {
        for (int lowRes = 0; lowRes <= 1; lowRes++) {
            app_start_demo_game(q);
            app_goto(SCR_GAME);
            g_settings.lowRes = (uint8_t)lowRes;
            uint64_t polys = 0, pixels = 0;
            clock_t t0 = clock();
            int frames = 0;
            for (int i = 0; i < 1800; i++) {
                host_frame(0);
                if (i % 2) continue;
                g_renderStats = RenderStats();
                g_rastStats = RastStats();
                app_render(&s_hb->full, &s_hb->low, &s_hinfo);
                polys += g_renderStats.polysDrawn;
                pixels += g_rastStats.pixels;
                frames++;
            }
            double ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC / frames;
            printf("  quality %d lowres %d: %.3f ms/frame (incl. sim), avg %llu polys, %llu px\n", q, lowRes, ms,
                   (unsigned long long)(polys / frames), (unsigned long long)(pixels / frames));
        }
    }
    g_settings.lowRes = 0;
    return 0;
}
#endif

int main(int argc, char **argv) {
    if (!plat_init(argc, argv)) return 1;
    Buffers buf;
    if (!alloc_buffers(&buf)) {
        free_buffers(&buf);
        plat_shutdown();
        return 2;
    }
    if (!display_init()) {
        free_buffers(&buf);
        plat_shutdown();
        return 3;
    }
    input_init();
    engine_init();
    app_init();

    int rc = 0;
#ifdef _TINSPIRE
    run_game_loop(&buf, 0);
#else
    s_hb = &buf;
    if (argc > 1 && !strcmp(argv[1], "--shots")) {
        if (argc > 2) s_outDir = argv[2];
        rc = host_screenshots();
    } else if (argc > 1 && !strcmp(argv[1], "--timing")) {
        rc = host_render_timing();
    } else {
        // Headless smoke run of the real loop (title screen for 120 frames)
        int n = run_game_loop(&buf, argc > 1 ? atoi(argv[1]) : 120);
        printf("ran %d frames of the main loop; use --shots <dir> or --timing\n", n);
    }
#endif
    save_write();
    display_shutdown();
    free_buffers(&buf);
    plat_shutdown();
    return rc;
}
