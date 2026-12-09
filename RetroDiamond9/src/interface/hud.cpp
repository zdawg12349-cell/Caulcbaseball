// RETRO DIAMOND 9 - hud.cpp
#include "hud.h"
#include "text.h"
#include "scoreboard.h"
#include "../engine/rasterizer.h"
#include "../engine/renderer.h"
#include "../gameplay/game_state.h"
#include <stdio.h>
#include <string.h>

static int s_scale = 1;

static bool proj(Vec3f p, int *x, int *y) {
    if (!r_project(p, x, y)) return false;
    *x *= s_scale;
    *y *= s_scale;
    return true;
}

static uint16_t team_col(int t) {
    const TeamData *d = team_get(t);
    return rgb565(d->jersey[0], d->jersey[1], d->jersey[2]);
}

static uint16_t team_cap(int t) {
    const TeamData *d = team_get(t);
    return rgb565(d->cap[0], d->cap[1], d->cap[2]);
}

// ---------------------------------------------------------------- scorebug
static void draw_scorebug(void) {
    const RulesState *r = &g.rules;
    const int x = 4, y = 4, w = 146, h = 28;
    ui_panel(x, y, w, h);
    char buf[16];
    for (int t = 0; t < 2; t++) {
        int ry = y + 3 + t * 12;
        int team = g.cfg.team[t];
        rast_fill_rect(x + 2, ry - 1, 34, 11, team_cap(team));
        rast_fill_rect(x + 2, ry - 1, 3, 11, team_col(team));
        text_draw(x + 8, ry + 1, team_get(team)->abbr, COL_WHITE);
        text_format(buf, (int)sizeof(buf), "%d", r->score[t]);
        text_right(x + 56, ry + 1, buf, t == rules_batting(r) ? COL_YELLOW : COL_WHITE);
        if (t == rules_batting(r)) rast_fill_rect(x + 38, ry + 3, 2, 3, COL_YELLOW);
    }
    rast_vline(x + 60, y + 2, h - 4, rgb565(70, 84, 120));
    // inning
    if (g.cfg.mode == MODE_EXHIBITION) {
        text_format(buf, (int)sizeof(buf), "%c%d", r->half == 0 ? '^' : '`', r->inning);
        text_draw(x + 64, y + 4, buf, COL_WHITE);
    } else {
        text_draw(x + 64, y + 4, g.cfg.mode == MODE_HR_DERBY ? "HRD" : (g.cfg.mode == MODE_BAT_PRACTICE ? "BP" : "PP"),
                  COL_GOLD);
    }
    // bases diamond
    int bx = x + 94, by = y + 15;
    ui_diamond(bx + 7, by, 4, r->bases[0] >= 0 ? COL_YELLOW : rgb565(80, 90, 110), r->bases[0] >= 0);   // 1B
    ui_diamond(bx, by - 7, 4, r->bases[1] >= 0 ? COL_YELLOW : rgb565(80, 90, 110), r->bases[1] >= 0);   // 2B
    ui_diamond(bx - 7, by, 4, r->bases[2] >= 0 ? COL_YELLOW : rgb565(80, 90, 110), r->bases[2] >= 0);   // 3B
    // count and outs
    text_format(buf, (int)sizeof(buf), "%d-%d", r->balls, r->strikes);
    text_draw(x + 112, y + 4, buf, COL_WHITE);
    for (int i = 0; i < 2; i++) ui_dot(x + 116 + i * 8, y + 19, 2, i < r->outs ? COL_ORANGE : rgb565(70, 78, 96));
    text_draw(x + 133, y + 16, "O", COL_GRAY, FONT_SMALL);
    if (r->outs >= 3) ui_dot(x + 128, y + 19, 2, COL_ORANGE);
}

// ---------------------------------------------------------------- matchup bar
static void draw_matchup(void) {
    const RulesState *r = &g.rules;
    int bs = rules_batting(r), fs = rules_fielding(r);
    const BatterStats &b = r->bat[bs][r->batter[bs]];
    char buf[48];
    ui_panel(0, 222, 320, 18);
    text_format(buf, (int)sizeof(buf), "%d. %.15s", r->batter[bs] + 1, game_batter_name());
    text_draw(4, 224, buf, COL_WHITE);
    text_format(buf, (int)sizeof(buf), "%d-%d", b.h, b.ab);
    text_draw(4, 232, buf, COL_GRAY, FONT_SMALL);
    if (b.hr) {
        text_format(buf, (int)sizeof(buf), "%d HR", b.hr);
        text_draw(28, 232, buf, COL_GOLD, FONT_SMALL);
    }
    const PitcherStats &p = r->pit[fs][r->curPitcher[fs]];
    text_format(buf, (int)sizeof(buf), "P: %.15s", game_pitcher_name());
    text_right(316, 224, buf, COL_WHITE);
    float fat = pitch_fatigue(game_current_pitcher(), p.pitches);
    text_format(buf, (int)sizeof(buf), "PC %d", p.pitches);
    text_right(316, 232, buf, COL_GRAY, FONT_SMALL);
    // stamina bar
    int sw = (int)(40.0f * (1.0f - fclamp(fat, 0.0f, 1.0f)));
    rast_fill_rect(232, 233, 40, 3, rgb565(50, 50, 60));
    rast_fill_rect(232, 233, sw, 3, fat > 0.7f ? COL_RED : (fat > 0.3f ? COL_YELLOW : COL_GREEN));
}

// ---------------------------------------------------------------- zone / cursor / pitcher UI
static void draw_box3d(float x0, float y0, float x1, float y1, uint16_t c) {
    int ax, ay, bx, by, cx, cy, dx, dy;
    if (!proj(v3(x0, y0, PLATE_Z), &ax, &ay) || !proj(v3(x1, y0, PLATE_Z), &bx, &by) ||
        !proj(v3(x1, y1, PLATE_Z), &cx, &cy) || !proj(v3(x0, y1, PLATE_Z), &dx, &dy))
        return;
    rast_line(ax, ay, bx, by, c);
    rast_line(bx, by, cx, cy, c);
    rast_line(cx, cy, dx, dy, c);
    rast_line(dx, dy, ax, ay, c);
}

static bool pitch_view_active(void) {
    return g.phase == PH_PREPITCH || g.phase == PH_WINDUP || g.phase == PH_PITCH || g.phase == PH_PITCH_END;
}

static void draw_zone_ui(void) {
    if (!pitch_view_active() || g.camMode == CAM_OVERVIEW) return;
    bool show = g.userBatting || g.userPitching;
    if (!show) return;
    draw_box3d(-0.708f, ZONE_BOT + 0.12f, 0.708f, ZONE_TOP - 0.12f, rgb565(230, 230, 240));
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    if (g.userBatting && g.cfg.batMode == BATMODE_ZONE) {
        const PlayerData *b = game_current_batter();
        float w = (0.42f + b->contact * 0.0025f) * dp->userPci, h = w * 0.75f;
        draw_box3d(g.pciX - w, g.pciY - h, g.pciX + w, g.pciY + h, COL_YELLOW);
        int cx, cy;
        if (proj(v3(g.pciX, g.pciY, PLATE_Z), &cx, &cy)) {
            rast_hline(cx - 3, cy, 7, COL_YELLOW);
            rast_vline(cx, cy - 3, 7, COL_YELLOW);
        }
    }
    if (g.userPitching && (g.phase == PH_PREPITCH || g.phase == PH_WINDUP)) {
        int cx, cy;
        if (proj(g.aim, &cx, &cy)) {
            rast_disc(cx, cy, 3, COL_ORANGE);
            rast_rect(cx - 6, cy - 6, 13, 13, COL_WHITE);
        }
    }
    // where the last pitch crossed
    if (g.phase == PH_PITCH_END) {
        int cx, cy;
        if (proj(g.pitch.plate, &cx, &cy)) {
            rast_disc(cx, cy, 2, g.pitch.strike ? COL_RED : COL_GREEN);
        }
    }
}

static void draw_pitch_select(void) {
    if (!g.userPitching || !(g.phase == PH_PREPITCH || g.phase == PH_WINDUP)) return;
    const PlayerData *pd = game_current_pitcher();
    int fs = rules_fielding(&g.rules);
    float fat = pitch_fatigue(pd, g.rules.pit[fs][g.rules.curPitcher[fs]].pitches);
    int x = 224, y = 40;
    ui_panel(x, y, 92, 44);
    char buf[32];
    for (int t = 0; t < PITCH_TYPES; t++) {
        bool sel = t == g.selPitch;
        if (sel) rast_fill_rect(x + 1, y + 2 + t * 13, 90, 12, rgb565(40, 70, 130));
        text_format(buf, (int)sizeof(buf), "%d %s", t + 1, pitch_name(t));
        text_draw(x + 4, y + 4 + t * 13, buf, sel ? COL_YELLOW : COL_WHITE, FONT_SMALL);
        text_format(buf, (int)sizeof(buf), "%d", (int)pitch_type_speed(pd, t, fat));
        text_right(x + 88, y + 4 + t * 13, buf, COL_GRAY, FONT_SMALL);
    }
    if (g.phase == PH_PREPITCH) text_center(160, 206, "ARROWS: AIM   1-3: PITCH   ENTER: THROW", COL_WHITE, FONT_SMALL, 1, true);
}

static void draw_meter(void) {
    if (!g.userPitching || g.phase != PH_WINDUP) return;
    int x = 100, y = 196, w = 120, h = 10;
    ui_panel(x - 2, y - 2, w + 4, h + 4);
    rast_fill_rect(x, y, w, h, rgb565(40, 44, 60));
    int z0 = (int)(0.82f * w), z1 = (int)(0.94f * w);
    rast_fill_rect(x + (int)(0.6f * w), y, z0 - (int)(0.6f * w), h, rgb565(180, 150, 40));
    rast_fill_rect(x + z0, y, z1 - z0, h, COL_GREEN);
    int nx = x + (int)(fclamp(g.meterPos, 0.0f, 1.0f) * (w - 1));
    rast_fill_rect(nx - 1, y - 3, 3, h + 6, COL_WHITE);
    text_center(160, y - 11, g.meterStopped ? "" : "PRESS ENTER IN THE GREEN", COL_WHITE, FONT_SMALL, 1, true);
}

static void draw_pitch_info(void) {
    if (!(g.phase == PH_PITCH || g.phase == PH_PITCH_END || (g.phase == PH_LIVE && g.playTime < 1.5f))) return;
    if (g.phase == PH_PITCH && g.phaseTime < 0.05f) return;
    char buf[32];
    text_format(buf, (int)sizeof(buf), "%d MPH %s", (int)(g.pitch.mph + 0.5f), pitch_short(g.pitch.type));
    ui_panel(236, 36, 80, 12);
    text_right(312, 39, buf, COL_WHITE);
}

// ---------------------------------------------------------------- live play
static void draw_fielder_marker(void) {
    if (g.phase != PH_LIVE || g.userFielder < 0) return;
    const Fielder *f = &g.f[g.userFielder];
    int x, y;
    if (proj(v3add(f->ent.pos, v3(0, 7.2f, 0)), &x, &y)) {
        for (int i = 0; i < 5; i++) rast_hline(x - 4 + i, y - 5 + i, 9 - 2 * i, COL_GOLD);
    }
    if (f->hasBall) text_center(160, 206, "THROW: 1  2  3  4(HOME)   ENTER: AUTO", COL_YELLOW, FONT_SMALL, 1, true);
    else text_center(160, 206, "ARROWS: MOVE   MENU: SWITCH FIELDER", COL_WHITE, FONT_SMALL, 1, true);
}

// Runners far from the camera are only a few pixels tall: mark each with an
// arrow in the batting team's color so every runner can be followed.
static void draw_runner_markers(void) {
    if (g.phase != PH_LIVE && g.phase != PH_RESULT) return;
    uint16_t c = team_col(game_batting_team());
    for (int i = 0; i < MAX_RUNNERS; i++) {
        const Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE || !r->ent.visible) continue;
        Vec3f mid = v3add(r->ent.pos, v3(0, 3.0f, 0));
        if (r_pixels_per_foot(mid) * 6.0f * s_scale >= 22.0f) continue;   // big enough to see
        int x, y;
        if (!proj(v3add(r->ent.pos, v3(0, 7.0f, 0)), &x, &y)) continue;
        for (int k = 0; k < 5; k++) rast_hline(x - 5 + k, y - 7 + k, 11 - 2 * k, COL_BLACK);
        for (int k = 0; k < 4; k++) rast_hline(x - 4 + k, y - 7 + k, 9 - 2 * k, c);
    }
}

// OUT / SAFE calls over the spot of the play
static void draw_calls(void) {
    if (g.phase != PH_LIVE && g.phase != PH_RESULT) return;
    for (int i = 0; i < 4; i++) {
        const auto &bc = g.calls[i];
        if (bc.time <= 0.0f) continue;
        int x, y;
        if (!proj(v3add(bc.pos, v3(0, 9.0f, 0)), &x, &y)) continue;
        const char *s = bc.out ? "OUT!" : "SAFE!";
        int w = text_width(s, FONT_NORMAL, 2) + 10;
        // keep the call on screen, clear of the scorebug and the bottom bar
        if (x < w / 2 + 2) x = w / 2 + 2;
        if (x > 318 - w / 2) x = 318 - w / 2;
        if (y < 44) y = 44;
        if (y > 176) y = 176;
        rast_tint_rect(x - w / 2, y - 4, w, 22, COL_NAVY, 210);
        rast_hline(x - w / 2, y - 4, w, bc.out ? COL_RED : COL_GREEN);
        text_center(x, y, s, bc.out ? COL_RED : COL_GREEN, FONT_NORMAL, 2, true);
    }
}

static void draw_runner_hint(void) {
    if (g.phase != PH_LIVE || !g.userBatting || g.cfg.mode != MODE_EXHIBITION) return;
    text_center(160, 206, "UP: RUNNERS ADVANCE   DOWN: RUNNERS RETREAT", COL_WHITE, FONT_SMALL, 1, true);
}

static void draw_bat_hint(void) {
    if (!g.userBatting || !(g.phase == PH_PREPITCH || g.phase == PH_WINDUP)) return;
    if (g.cfg.batMode == BATMODE_TIMING)
        text_center(160, 206, "ENTER: SWING  (UP: LIFT  DOWN: GROUNDER  CTRL: POWER)", COL_WHITE, FONT_SMALL, 1, true);
    else
        text_center(160, 206, "ARROWS: MOVE CURSOR   ENTER: SWING   CTRL: POWER", COL_WHITE, FONT_SMALL, 1, true);
}

// ---------------------------------------------------------------- banners / modes
static void draw_banner(void) {
    if (g.bannerTime > 0 && g.banner[0]) {
        int len = text_width(g.banner, FONT_NORMAL, 2);
        int w = len + 24;
        if (w < 140) w = 140;
        int y = 62;
        rast_tint_rect(160 - w / 2, y - 6, w, g.banner2[0] ? 34 : 26, COL_NAVY, 200);
        rast_hline(160 - w / 2, y - 6, w, COL_GOLD);
        uint16_t col = COL_WHITE;
        if (!strncmp(g.banner, "HOME RUN", 8) || !strncmp(g.banner, "INSIDE", 6) || !strncmp(g.banner, "GRAND", 5)) col = COL_GOLD;
        else if (strstr(g.banner, "ERROR")) col = COL_RED;
        text_center(160, y, g.banner, col, FONT_NORMAL, 2, true);
        if (g.banner2[0]) text_center(160, y + 18, g.banner2, COL_SKY, FONT_NORMAL, 1, true);
    }
    if (g.feedbackTime > 0 && g.feedback[0]) {
        uint16_t c = !strncmp(g.feedback, "PERFECT", 7) ? COL_GREEN : (!strncmp(g.feedback, "GOOD", 4) ? COL_YELLOW : COL_ORANGE);
        text_center(160, 186, g.feedback, c, FONT_NORMAL, 1, true);
    }
}

static void draw_mode_panel(void) {
    const PracticeStats *p = &g.prac;
    char buf[48];
    if (g.cfg.mode == MODE_HR_DERBY) {
        ui_panel(222, 4, 94, 28);
        text_format(buf, (int)sizeof(buf), "HOME RUNS %d", p->derbyHR);
        text_draw(226, 7, buf, COL_GOLD);
        text_format(buf, (int)sizeof(buf), "OUTS %d/%d  LONG %d", p->derbyOuts, g.cfg.derbyOuts, (int)p->longest);
        text_draw(226, 19, buf, COL_WHITE, FONT_SMALL);
    } else if (g.cfg.mode == MODE_BAT_PRACTICE) {
        ui_panel(206, 4, 110, 28);
        if (p->lastValid) {
            text_format(buf, (int)sizeof(buf), "EV %d  LA %d", (int)p->lastExit, (int)p->lastLaunch);
            text_draw(210, 7, buf, COL_WHITE);
            text_format(buf, (int)sizeof(buf), "DIST %d FT  BEST EV %d", (int)p->lastDist, (int)p->bestExit);
            text_draw(210, 19, buf, COL_GRAY, FONT_SMALL);
        } else {
            text_draw(210, 7, "BATTING PRACTICE", COL_GOLD);
            text_format(buf, (int)sizeof(buf), "SWINGS %d  HR %d", p->swings, p->homers);
            text_draw(210, 19, buf, COL_GRAY, FONT_SMALL);
        }
    } else if (g.cfg.mode == MODE_PITCH_PRACTICE) {
        ui_panel(206, 4, 110, 28);
        int tot = p->strikes + p->balls;
        text_format(buf, (int)sizeof(buf), "K %d  BB %d  H %d", p->ks, p->walks, p->hitsAllowed);
        text_draw(210, 7, buf, COL_WHITE);
        text_format(buf, (int)sizeof(buf), "STRIKE%% %d  PITCHES %d", tot ? p->strikes * 100 / tot : 0, tot);
        text_draw(210, 19, buf, COL_GRAY, FONT_SMALL);
    }
}

static void draw_inning_break(void) {
    if (g.phase != PH_INNING_END && g.phase != PH_GAME_OVER) return;
    char buf[32];
    const RulesState *r = &g.rules;
    if (g.phase == PH_GAME_OVER) {
        text_center(160, 52, "FINAL", COL_GOLD, FONT_NORMAL, 2, true);
    } else {
        text_format(buf, (int)sizeof(buf), "%s OF THE %d%s", r->half == 0 ? "MIDDLE" : "END", r->inning,
                 r->inning == 1 ? "ST" : r->inning == 2 ? "ND" : r->inning == 3 ? "RD" : "TH");
        text_center(160, 52, buf, COL_WHITE, FONT_NORMAL, 2, true);
    }
    scoreboard_draw_line(160, 80, r, g.cfg.team);
    text_center(160, 130, "ENTER: CONTINUE", COL_GRAY, FONT_NORMAL, 1, true);
}

static int s_lastCam = -1;
static float s_camLabel = 0;

void hud_draw_fps(int fps) {
    char buf[12];
    text_format(buf, (int)sizeof(buf), "%d FPS", fps);
    rast_fill_rect(276, 226 - 12, 42, 9, COL_BLACK);
    text_draw(278, 226 - 11, buf, fps >= 30 ? COL_GREEN : (fps >= 20 ? COL_YELLOW : COL_RED), FONT_SMALL);
}

void hud_draw_game(int projScale, int fps, bool showFps) {
    s_scale = projScale;
    if (g.phase == PH_INNING_END || g.phase == PH_GAME_OVER) {
        draw_inning_break();
        if (showFps) hud_draw_fps(fps);
        return;
    }
    draw_zone_ui();
    draw_scorebug();
    draw_mode_panel();
    draw_matchup();
    draw_pitch_select();
    draw_meter();
    draw_pitch_info();
    draw_runner_markers();
    draw_calls();
    draw_fielder_marker();
    draw_runner_hint();
    draw_bat_hint();
    draw_banner();
    if (g.camMode != s_lastCam) {
        if (s_lastCam >= 0) s_camLabel = 1.2f;
        s_lastCam = g.camMode;
    }
    if (s_camLabel > 0) {
        static const char *kCam[CAM_MODES] = {"CAMERA: AUTO", "CAMERA: BATTER", "CAMERA: PITCHER", "CAMERA: OVERVIEW"};
        text_center(160, 40, kCam[g.camMode], COL_SKY, FONT_NORMAL, 1, true);
        s_camLabel -= 1.0f / 30.0f;
    }
    if (showFps) hud_draw_fps(fps);
}
