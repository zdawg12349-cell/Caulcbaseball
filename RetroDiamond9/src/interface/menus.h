// RETRO DIAMOND 9 - menus.h
// Top-level application flow: title, menus, setup screens, the game itself,
// pause/bullpen/box score, end-of-game screens, statistics and the built-in
// benchmark. main.cpp drives it with a fixed 60 Hz step and renders it.
#ifndef RD9_MENUS_H
#define RD9_MENUS_H

#include "../engine/rasterizer.h"

enum AppScreen {
    SCR_TITLE = 0, SCR_MAIN, SCR_SETUP_GAME, SCR_SETUP_MODE, SCR_TEAMS, SCR_SETTINGS, SCR_STATS, SCR_CONTROLS,
    SCR_GAME, SCR_PAUSE, SCR_BULLPEN, SCR_BOX, SCR_FINAL, SCR_MODE_RESULT, SCR_BENCH, SCR_BENCH_RESULT, SCR_QUIT,
};

struct AppFrameInfo {
    int fps;
    float frameMs, renderMs;
};

void app_init(void);
void app_step(float dt);
// full: 320x240 target. low: 160x120 target used for low-res 3D rendering.
void app_render(const RenderTarget *full, const RenderTarget *low, const AppFrameInfo *info);
bool app_quit(void);
int app_screen(void);
int app_frame_cap(void);       // desired frames per second (0 = uncapped)
void app_apply_settings(void);
// benchmark bookkeeping (called by main with measured frame times)
void app_bench_frame(float frameMs, float renderMs);
// host tooling
void app_goto(int screen);
void app_start_demo_game(int quality);

#endif
