// RETRO DIAMOND 9 - frame cost probe (ARM926 build under qemu-arm)
//
// usage: frame_cost <simSteps> <renderFrames> <quality 0-2> <lowRes 0/1> [stride]
//
// Initializes the engine, starts the CPU-vs-CPU demo game, advances it by
// simSteps fixed steps, then renders renderFrames frames through app_render()
// (3D scene + HUD), with `stride` sim steps between frames (default 1). tools/arm_frame_cost.sh runs
// it with different arguments under qemu's one-instruction-per-block exec log
// and subtracts the runs, which yields the number of ARM instructions a frame
// and a sim step execute. That is an instruction count, NOT a timing: the
// real calculator adds cache misses and memory stalls on top.
#include "engine/renderer.h"
#include "entities/player.h"
#include "entities/stadium.h"
#include "interface/app.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include "system/save.h"
#include <stdio.h>
#include <stdlib.h>

static uint16_t s_full[320 * 240];
static int32_t s_fullZ[320 * 240];
static uint16_t s_low[160 * 120];
static int32_t s_lowZ[160 * 120];

int main(int argc, char **argv) {
    int steps = argc > 1 ? atoi(argv[1]) : 120;
    int frames = argc > 2 ? atoi(argv[2]) : 0;
    int quality = argc > 3 ? atoi(argv[3]) : 1;
    int lowRes = argc > 4 ? atoi(argv[4]) : 0;
    int stride = argc > 5 ? atoi(argv[5]) : 1;
    plat_init(0, 0);
    input_init();
    r_init();
    stadium_build();
    player_model_init();
    settings_defaults(&g_settings);
    g_settings.quality = (uint8_t)quality;
    g_settings.lowRes = (uint8_t)lowRes;
    app_start_demo_game(quality);
    app_goto(SCR_GAME);
    for (int i = 0; i < steps; i++) app_step(1.0f / 60.0f);
    RenderTarget full = {s_full, s_fullZ, 320, 240};
    RenderTarget low = {s_low, s_lowZ, 160, 120};
    AppFrameInfo info = {30, 33.3f, 0};
    uint32_t sum = 0;
    for (int f = 0; f < frames; f++) {
        app_render(&full, &low, &info);
        for (int k = 0; k < stride; k++) app_step(1.0f / 60.0f);
        sum += s_full[(f * 7919) % (320 * 240)];
    }
    printf("steps %d frames %d quality %d lowres %d checksum %u\n", steps, frames, quality, lowRes, (unsigned)sum);
    return 0;
}
