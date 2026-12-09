// RETRO DIAMOND 9 - renderer tests (rasterizer, depth, clipping, scene, text)
#include "test_framework.h"
#include "engine/renderer.h"
#include "entities/stadium.h"
#include "interface/scene.h"
#include "interface/text.h"
#include "gameplay/game_state.h"
#include <string.h>

static uint16_t s_col[320 * 240];
static int32_t s_dep[320 * 240];
static RenderTarget s_rt = {s_col, s_dep, 320, 240};

static void clear(uint16_t c) {
    for (int i = 0; i < 320 * 240; i++) {
        s_col[i] = c;
        s_dep[i] = 0;
    }
}

static int count_color(uint16_t c) {
    int n = 0;
    for (int i = 0; i < 320 * 240; i++) n += s_col[i] == c;
    return n;
}

TEST(render_fill_rect_clips_to_target) {
    rast_set_target(&s_rt);
    clear(0);
    rast_fill_rect(-50, -50, 100, 100, 0xFFFF);
    CHECK_EQ(count_color(0xFFFF), 50 * 50);
    clear(0);
    rast_fill_rect(300, 220, 100, 100, 0x1234);
    CHECK_EQ(count_color(0x1234), 20 * 20);
}

TEST(render_rgb565_packing) {
    CHECK_EQ(rgb565(255, 255, 255), 0xFFFF);
    CHECK_EQ(rgb565(255, 0, 0), 0xF800);
    CHECK_EQ(rgb565(0, 255, 0), 0x07E0);
    CHECK_EQ(rgb565(0, 0, 255), 0x001F);
    CHECK_EQ(rgb565_lerp(0x0000, 0xFFFF, 0), 0x0000);
    CHECK_EQ(rgb565_lerp(0x0000, 0xFFFF, 256), 0xFFFF);
}

TEST(render_polygon_fill_covers_expected_area) {
    rast_set_target(&s_rt);
    clear(0);
    // a 100x50 screen-space quad (16.16 coordinates)
    SVert v[4];
    memset(v, 0, sizeof(v));
    int xs[4] = {50, 150, 150, 50}, ys[4] = {60, 60, 110, 110};
    for (int i = 0; i < 4; i++) {
        v[i].x = xs[i] << 16;
        v[i].y = ys[i] << 16;
        v[i].d = 1 << 16;
    }
    rast_polygon(v, 4, 0xF800, 0, 0);
    int n = count_color(0xF800);
    CHECK_RANGE(n, 100 * 50 - 200, 100 * 50 + 200);
}

TEST(render_depth_test_keeps_nearest_surface) {
    test_engine_init();
    rast_set_target(&s_rt);
    clear(0);
    SVert v[4];
    memset(v, 0, sizeof(v));
    int xs[4] = {100, 220, 220, 100}, ys[4] = {80, 80, 160, 160};
    // near polygon first (larger 1/z), then a far one: far must not overwrite
    for (int i = 0; i < 4; i++) {
        v[i].x = xs[i] << 16;
        v[i].y = ys[i] << 16;
        v[i].d = 4 << 16;
    }
    rast_polygon(v, 4, 0x07E0, RAST_DEPTH_TEST | RAST_DEPTH_WRITE, 0);
    for (int i = 0; i < 4; i++) v[i].d = 1 << 16;
    rast_polygon(v, 4, 0x001F, RAST_DEPTH_TEST | RAST_DEPTH_WRITE, 0);
    CHECK_EQ(count_color(0x001F), 0);
    CHECK(count_color(0x07E0) > 120 * 80 - 400);
}

TEST(render_scene_draws_sky_field_and_stands) {
    test_engine_init();
    Camera cam;
    camera_init(&cam);
    camera_set(&cam, v3(0, 60, -120), v3(0, 0, 200), 60);
    camera_snap(&cam);
    camera_update(&cam, 0.016f, 1.0f);
    for (int q = 0; q <= 2; q++) {
        r_set_quality(q);
        clear(0x0001);
        g_renderStats = RenderStats();
        r_begin(&cam, &s_rt);
        r_clear_sky();
        stadium_draw_ground();
        stadium_draw_structures();
        CHECK_EQ(count_color(0x0001), 0);        // every pixel written
        CHECK(g_renderStats.polysDrawn > 100);
        // top rows are sky (bluish), bottom center is field (greenish/brown)
        uint16_t sky = s_col[2 * 320 + 160], field = s_col[200 * 320 + 160];
        int sb = sky & 31, sr = sky >> 11;
        int fg = (field >> 5) & 63, fb = field & 31;
        CHECK(sb > sr);
        CHECK(fg > fb);
    }
    r_set_quality(QUALITY_MEDIUM);
}

TEST(render_quality_levels_scale_work) {
    test_engine_init();
    Camera cam;
    camera_init(&cam);
    camera_set(&cam, v3(-60, 40, -90), v3(0, 10, 150), 64);
    camera_snap(&cam);
    camera_update(&cam, 0.016f, 1.0f);
    uint32_t polys[3];
    for (int q = 0; q <= 2; q++) {
        r_set_quality(q);
        g_renderStats = RenderStats();
        r_begin(&cam, &s_rt);
        r_clear_sky();
        stadium_draw_ground();
        stadium_draw_structures();
        polys[q] = g_renderStats.polysDrawn;
    }
    CHECK(polys[0] < polys[2]);
    CHECK(polys[1] <= polys[2]);
    r_set_quality(QUALITY_MEDIUM);
}

TEST(render_camera_inside_geometry_does_not_crash) {
    test_engine_init();
    Camera cam;
    camera_init(&cam);
    // cameras placed in awkward spots: inside the stands, below ground, at the fence
    Vec3f spots[5] = {v3(0, 0.2f, 404), v3(-250, 30, 250), v3(0, -5, 0), v3(300, 80, 0), v3(0, 1.0f, 60.5f)};
    for (int i = 0; i < 5; i++) {
        camera_set(&cam, spots[i], v3(0, 0, 100), 70);
        camera_snap(&cam);
        camera_update(&cam, 0.016f, 1.0f);
        r_begin(&cam, &s_rt);
        r_clear_sky();
        stadium_draw_ground();
        stadium_draw_structures();
    }
    CHECK(true);
}

TEST(render_full_game_frame_and_low_res_upscale) {
    test_engine_init();
    GameConfig c;
    memset(&c, 0, sizeof(c));
    c.mode = MODE_EXHIBITION;
    c.team[0] = 0;
    c.team[1] = 1;
    c.difficulty = 1;
    c.innings = 9;
    c.seed = 11;
    c.fieldAssist = c.autoRun = true;
    game_init(&c);
    for (int i = 0; i < 600; i++) game_step(SIM_DT);
    clear(0x0001);
    scene_draw_game(&s_rt);
    CHECK_EQ(count_color(0x0001), 0);
    static uint16_t lc[160 * 120];
    static int32_t ld[160 * 120];
    RenderTarget low = {lc, ld, 160, 120};
    scene_draw_game(&low);
    rast_upscale2x(&low, &s_rt);
    // every 2x2 block equals its source pixel
    int bad = 0;
    for (int y = 0; y < 120; y++)
        for (int x = 0; x < 160; x++) {
            uint16_t p = lc[y * 160 + x];
            bad += s_col[(2 * y) * 320 + 2 * x] != p || s_col[(2 * y + 1) * 320 + 2 * x + 1] != p;
        }
    CHECK_EQ(bad, 0);
    // projection of the plate lands near the screen center-bottom in the batter view
    int sx, sy;
    camera_set(&g.cam, v3(0, 7.5f, -16), v3(0, -0.5f, 40), 48);
    camera_snap(&g.cam);
    camera_update(&g.cam, 0.016f, 1.0f);
    r_begin(&g.cam, &s_rt);
    CHECK(r_project(v3(0, 2.5f, PLATE_Z), &sx, &sy));
    CHECK_RANGE(sx, 150, 170);
    CHECK_RANGE(sy, 130, 210);
    CHECK(!r_project(v3(0, 2.0f, -40), &sx, &sy));   // behind the camera
}

TEST(render_text_metrics_and_drawing) {
    test_engine_init();
    CHECK_EQ(text_width("ABC", FONT_NORMAL, 1), 18 - 1);
    CHECK_EQ(text_width("ABC", FONT_NORMAL, 2), 2 * (18 - 1));
    CHECK_EQ(text_width("AB", FONT_SMALL, 1), 8 - 1);
    rast_set_target(&s_rt);
    clear(0);
    text_draw(10, 10, "RETRO DIAMOND 9", 0xFFFF);
    int lit = count_color(0xFFFF);
    CHECK(lit > 60);
    // nothing drawn outside the text box
    int outside = 0;
    for (int y = 0; y < 240; y++)
        for (int x = 0; x < 320; x++) {
            bool in = x >= 10 && x < 10 + text_width("RETRO DIAMOND 9") && y >= 10 && y < 10 + text_height();
            if (!in && s_col[y * 320 + x] == 0xFFFF) outside++;
        }
    CHECK_EQ(outside, 0);
    text_draw(-30, -3, "CLIPPED", 0xFFFF);   // partially off-screen: must not crash
    text_draw(310, 236, "CLIPPED", 0xFFFF);
}
