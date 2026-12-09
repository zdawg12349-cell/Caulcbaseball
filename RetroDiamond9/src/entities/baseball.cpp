// RETRO DIAMOND 9 - baseball.cpp
#include "baseball.h"
#include "../engine/renderer.h"
#include "../gameplay/ball_physics.h"

static Vec3f s_trail[BALL_TRAIL_LEN];
static int s_trailCount = 0, s_trailHead = 0, s_trailTick = 0;

void baseball_trail_reset(void) {
    s_trailCount = 0;
    s_trailHead = 0;
    s_trailTick = 0;
}

void baseball_trail_update(Vec3f pos, bool moving) {
    if (!moving) {
        baseball_trail_reset();
        return;
    }
    // one sample every 2 simulation steps (1/30 s)
    if ((s_trailTick++ & 1) != 0) return;
    s_trail[s_trailHead] = pos;
    s_trailHead = (s_trailHead + 1) % BALL_TRAIL_LEN;
    if (s_trailCount < BALL_TRAIL_LEN) s_trailCount++;
}

static void ground_disc(Vec3f c, float r, int n, uint16_t col, int flags) {
    Vec3x pts[8];
    if (n > 8) n = 8;
    for (int i = 0; i < n; i++) {
        float a = i * (2.0f * PI_F / n);
        pts[i] = v3x_from(v3(c.x + r * fsin(a), 0.03f, c.z + r * fcos(a)));
    }
    r_draw_poly(pts, n, col, flags);
}

void baseball_draw_shadow(Vec3f b) {
    if (b.y < 0.3f || b.y > 150.0f) return;
    ground_disc(b, 0.35f + b.y * 0.004f, 6, 0, PF_SHADOW);
}

void baseball_draw_landing_marker(Vec3f p) {
    ground_disc(p, 2.6f, 8, rgb565(255, 230, 60), PF_GROUND | PF_NOFOG);
    ground_disc(p, 1.6f, 8, rgb565(200, 60, 40), PF_GROUND | PF_NOFOG);
}

void baseball_draw(Vec3f pos, bool withTrail) {
    if (withTrail && r_quality() >= QUALITY_MEDIUM && s_trailCount > 1) {
        // oldest -> newest, fading from gray to white; the newest sample is
        // skipped because the ball itself covers it
        for (int k = 0; k < s_trailCount - 1; k++) {
            int idx = (s_trailHead - s_trailCount + k + 2 * BALL_TRAIL_LEN) % BALL_TRAIL_LEN;
            int shade = 120 + 120 * (k + 1) / s_trailCount;
            r_draw_dot(s_trail[idx], 1, rgb565(shade, shade, shade));
        }
    }
    r_draw_ball(pos, BALL_RADIUS);
}
