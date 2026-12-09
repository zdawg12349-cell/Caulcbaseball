// RETRO DIAMOND 9 - renderer tests (rasterizer, depth, clipping, scene, text)
#include "test_framework.h"
#include "engine/fastdiv.h"
#include "engine/renderer.h"
#include "entities/player.h"
#include "entities/stadium.h"
#include "interface/scene.h"
#include "interface/text.h"
#include "gameplay/game_state.h"
#include <limits.h>
#include <stdio.h>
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

// rd9_div64 must give exactly what the C operator gives (it replaced it in the
// rasterizer, the projection and the clipper)
TEST(render_fast_division_matches_c_division) {
    int bad = 0;
    const int64_t nums[] = {0, 1, -1, 7, -7, 65535, 65536, (1LL << 46), -(1LL << 46), 0x7FFFFFFFLL,
                            0x80000000LL, -0x80000000LL, (1LL << 62) - 1, -(1LL << 62), 0x123456789ALL};
    const int64_t dens[] = {1, -1, 2, 3, -3, 65536, 0x7FFFFFFFLL, -0x7FFFFFFFLL, 0x80000000LL,
                            -0x80000000LL, (1LL << 40), 12345};
    for (int64_t n : nums)
        for (int64_t d : dens) bad += rd9_div64(n, d) != n / d;
    // quotients right at the 31-bit boundary of the fast path
    for (int64_t d = 1; d < 0x7FFFFFFFLL; d = d * 3 + 1)
        for (int64_t q = 0x7FFFFFF0LL; q <= 0x80000002LL; q++)
            for (int64_t r = 0; r < 3 && r < d; r++) {
                int64_t n = q * d + r;
                bad += rd9_div64(n, d) != n / d;
                bad += rd9_div64(-n, d) != -n / d;
                bad += rd9_div64(n, -d) != n / -d;
            }
    // random magnitudes and signs
    uint64_t x = 0x9E3779B97F4A7C15ULL;
    for (int i = 0; i < 200000; i++) {
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        int64_t n = (int64_t)((x >> 1) >> (x & 63));
        x ^= x << 13; x ^= x >> 7; x ^= x << 17;
        int64_t d = (int64_t)(x >> (30 + (x & 31)));
        if (d == 0) d = 1;
        if (x & (1ULL << 40)) n = -n;
        if (x & (1ULL << 41)) d = -d;
        bad += rd9_div64(n, d) != n / d;
    }
    CHECK_EQ(bad, 0);
    // the projection reciprocal (checked exhaustively once; here: the near range,
    // powers of two and a stride across everything)
    bad = 0;
    for (int64_t z = 65536; z < 65536 + 300000; z++) bad += rd9_recip46((int32_t)z) != (1LL << 46) / z;
    for (int b = 16; b < 31; b++)
        for (int64_t z = (1LL << b) - 3; z <= (1LL << b) + 3; z++)
            if (z >= 65536) bad += rd9_recip46((int32_t)z) != (1LL << 46) / z;
    for (int64_t z = 65536; z < 0x80000000LL; z += 7919) bad += rd9_recip46((int32_t)z) != (1LL << 46) / z;
    CHECK_EQ(bad, 0);
}

// The bat joint comes before the right hand in the joint table; it must still be
// built from this player's hand, wherever the player stands and whatever player
// was updated before (regression: the bat once floated away from the batter).
TEST(render_player_bat_stays_in_the_hands) {
    test_engine_init();
    Uniform u;
    memset(&u, 0, sizeof(u));
    PlayerEntity other, batter;
    player_init(&other, v3(-150.0f, 0, 300.0f), 2.0f, &u, GEAR_GLOVE, false, ANIM_IDLE);
    const Vec3f spots[] = {v3(0, 0, 0), v3(2.6f, 0, 0.3f), v3(-2.6f, 0, 0.3f), v3(120.0f, 0, 250.0f)};
    for (int i = 0; i < 4; i++) {
        player_init(&batter, spots[i], 1.57f * i, &u, GEAR_BAT | GEAR_HELMET, i == 2, ANIM_BAT_STANCE);
        for (int f = 0; f < 3; f++) {
            player_update(&other, 1.0f / 60.0f);
            player_update(&batter, 1.0f / 60.0f);
            Vec3f d = v3sub(batter.batKnob, batter.handR);
            CHECK(v3len(d) < 0.5f);
            CHECK(v3len(v3sub(batter.batTip, batter.batKnob)) > 2.0f);
        }
    }
}

// The batting clips keep both hands on the handle: the stance holds the bat up
// over the back shoulder, and at the contact moment the barrel is over the plate
// at strike-zone height. Placement matches setup_batter() in game.cpp.
TEST(render_batter_grips_the_bat_through_every_swing) {
    test_engine_init();
    Uniform u;
    memset(&u, 0, sizeof(u));
    const int clips[3] = {ANIM_BAT_STANCE, ANIM_BAT_SWING, ANIM_BAT_CHECK};
    for (int lefty = 0; lefty <= 1; lefty++) {
        PlayerEntity p;
        const Vec3f pos = lefty ? v3(2.6f, 0, 0.7f) : v3(-2.6f, 0, 0.7f);
        player_init(&p, pos, lefty ? -PI_F * 0.5f : PI_F * 0.5f, &u, GEAR_BAT | GEAR_HELMET, lefty != 0, ANIM_BAT_STANCE);
        float worstGap = 0;
        for (int c = 0; c < 3; c++) {
            const float dur = anim_clip_duration(clips[c]);
            for (int i = 0; i * 0.01f <= dur + 1e-4f; i++) {
                anim_sample(clips[c], i * 0.01f, &p.anim.current);
                player_update_skeleton(&p);
                Vec3f bat = v3sub(p.batTip, p.batKnob);
                Vec3f grip = v3add(p.batKnob, v3scale(bat, 0.30f / v3len(bat)));   // where the second hand goes
                float gap = v3len(v3sub(p.handL, grip));
                if (gap > worstGap) worstGap = gap;
            }
        }
        CHECK(worstGap < 0.3f);
        // stance: hands at the shoulders, barrel well above them
        anim_sample(ANIM_BAT_STANCE, 0.0f, &p.anim.current);
        player_update_skeleton(&p);
        CHECK_RANGE(p.batKnob.y, 4.2, 5.2);
        CHECK(p.batTip.y - p.batKnob.y > 1.5f);
        // contact: the sweet spot crosses the plate (x within +-0.9 ft, just in front)
        anim_sample(ANIM_BAT_SWING, anim_event_time(ANIM_BAT_SWING), &p.anim.current);
        player_update_skeleton(&p);
        Vec3f sweet = v3add(p.batKnob, v3scale(v3sub(p.batTip, p.batKnob), 0.75f));
        CHECK_RANGE(sweet.x, -0.9, 0.9);
        CHECK_RANGE(sweet.y, 2.0, 3.6);
        CHECK_RANGE(sweet.z, 0.5, 2.6);
    }
}

// text_format replaced snprintf in the HUD: same output for what it supports
// (the truncation cases are deliberate)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-truncation"
TEST(render_text_format_matches_snprintf) {
    char a[64], b[64];
    int bad = 0;
#define FMT_SAME(size, ...)                                                        \
    do {                                                                           \
        memset(a, 'x', sizeof(a));                                                 \
        memset(b, 'x', sizeof(b));                                                 \
        int ra = text_format(a, size, __VA_ARGS__), rb = snprintf(b, size, __VA_ARGS__); \
        if (ra != rb || memcmp(a, b, sizeof(a)) != 0) bad++;                       \
    } while (0)
    const int ints[] = {0, 7, -7, 42, 100, -100, 12345, INT_MAX, INT_MIN};
    for (int v : ints) {
        FMT_SAME(64, "%d", v);
        FMT_SAME(64, "%d-%d", v, -v / 3);
        FMT_SAME(64, "PC %d", v);
        FMT_SAME(64, "%5d|%-5d|%05d|%3d", v, v, v, v);
        FMT_SAME(64, "%u", (unsigned)v);
        FMT_SAME(4, "%d MPH", v);
    }
    FMT_SAME(64, "%c%d", '^', 9);
    FMT_SAME(64, "%d. %.15s", 3, "Emmet Zephyr the Third");
    FMT_SAME(64, "P: %.15s", "Vic");
    FMT_SAME(64, "%d MPH %s", 92, "FB");
    FMT_SAME(64, "STRIKE%% %d  PITCHES %d", 64, 33);
    FMT_SAME(64, "%s OF THE %d%s", "MIDDLE", 3, "RD");
    FMT_SAME(64, "%-2s|%4s|%c", "C", "ab", 'Z');
    FMT_SAME(8, "%s", "a long string that is cut");
    FMT_SAME(1, "%d", 5);
#undef FMT_SAME
    CHECK_EQ(bad, 0);
}
#pragma GCC diagnostic pop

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
