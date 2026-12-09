// RETRO DIAMOND 9 - scoreboard.cpp
#include "scoreboard.h"
#include "text.h"
#include "../engine/rasterizer.h"
#include "../entities/stadium.h"
#include "../gameplay/teams.h"
#include <stdio.h>
#include <string.h>

static uint16_t team_col(int t) {
    const TeamData *d = team_get(t);
    return rgb565(d->jersey[0], d->jersey[1], d->jersey[2]);
}

static int first_shown_inning(const RulesState *r) {
    int last = r->inning > 9 ? r->inning : 9;
    return last - 8;   // show 9 columns ending at the current (or 9th) inning
}

void scoreboard_draw_line(int cx, int y, const RulesState *r, const int teams[2]) {
    const int labW = 30, colW = 12, rheW = 16;
    int w = labW + 9 * colW + 3 * rheW + 8;
    int x = cx - w / 2;
    ui_panel(x, y, w, 40);
    int first = first_shown_inning(r);
    char buf[16];
    int hx = x + 4 + labW;
    for (int i = 0; i < 9; i++) {
        snprintf(buf, sizeof(buf), "%d", first + i);
        text_center(hx + i * colW + colW / 2, y + 4, buf, COL_GOLD, FONT_NORMAL, 1, false);
    }
    const char *rhe[3] = {"R", "H", "E"};
    int rx = hx + 9 * colW;
    for (int k = 0; k < 3; k++) text_center(rx + k * rheW + rheW / 2, y + 4, rhe[k], COL_GOLD, FONT_NORMAL, 1, false);
    rast_hline(x + 2, y + 13, w - 4, rgb565(70, 84, 120));
    for (int t = 0; t < 2; t++) {
        int ry = y + 17 + t * 11;
        rast_fill_rect(x + 3, ry - 1, 3, 9, team_col(teams[t]));
        text_draw(x + 8, ry, team_get(teams[t])->abbr, COL_WHITE);
        for (int i = 0; i < 9; i++) {
            int inn = first + i;
            bool played = inn < r->inning || (inn == r->inning && (t == 0 || r->half == 1));
            if (r->gameOver && inn == r->inning && t == 1 && r->half == 0) played = false;
            if (inn > r->inning) played = false;
            if (!played) continue;
            snprintf(buf, sizeof(buf), "%d", r->lineRuns[t][inn - 1]);
            text_center(hx + i * colW + colW / 2, ry, buf, COL_WHITE, FONT_NORMAL, 1, false);
        }
        int vals[3] = {r->score[t], r->hits[t], r->errors[t]};
        for (int k = 0; k < 3; k++) {
            snprintf(buf, sizeof(buf), "%d", vals[k]);
            text_center(rx + k * rheW + rheW / 2, ry, buf, k == 0 ? COL_YELLOW : COL_WHITE, FONT_NORMAL, 1, false);
        }
    }
}

void scoreboard_draw_box(const RulesState *r, const int teams[2], int side) {
    const TeamData *td = team_get(teams[side]);
    char buf[64];
    rast_fill_rect(0, 0, 320, 240, COL_NAVY);
    rast_fill_rect(0, 0, 320, 18, team_col(teams[side]));
    snprintf(buf, sizeof(buf), "BOX SCORE - %s %s", td->city, td->name);
    text_shadow(6, 5, buf, COL_WHITE);
    static const char *kPos[10] = {"", "P", "C", "1B", "2B", "3B", "SS", "LF", "CF", "RF"};
    int y = 24;
    text_draw(6, y, "BATTER", COL_GOLD);
    const char *hdr[7] = {"AB", "R", "H", "RBI", "BB", "K", "HR"};
    for (int k = 0; k < 7; k++) text_right(178 + k * 21, y, hdr[k], COL_GOLD);
    y += 11;
    for (int i = 0; i < 9; i++) {
        const PlayerData *p = &td->batters[i];
        const char *nm = p->pos == 1 ? td->pitchers[r->curPitcher[side]].name : p->name;
        snprintf(buf, sizeof(buf), "%d %-2s %.16s", i + 1, kPos[p->pos], nm);
        text_draw(6, y, buf, i == r->batter[side] && !r->gameOver ? COL_YELLOW : COL_WHITE, FONT_NORMAL);
        const BatterStats &b = r->bat[side][i];
        int v[7] = {b.ab, b.r, b.h, b.rbi, b.bb, b.k, b.hr};
        for (int k = 0; k < 7; k++) {
            snprintf(buf, sizeof(buf), "%d", v[k]);
            text_right(178 + k * 21, y, buf, COL_WHITE);
        }
        y += 10;
    }
    y += 4;
    rast_hline(4, y, 312, rgb565(70, 84, 120));
    y += 5;
    text_draw(6, y, "PITCHER", COL_GOLD);
    const char *ph[6] = {"IP", "H", "R", "BB", "K", "P"};
    for (int k = 0; k < 6; k++) text_right(199 + k * 21, y, ph[k], COL_GOLD);
    y += 11;
    for (int i = 0; i < 3; i++) {
        const PitcherStats &p = r->pit[side][i];
        if (p.pitches == 0 && i != r->curPitcher[side]) continue;
        snprintf(buf, sizeof(buf), "%s %.18s", i == 0 ? "SP" : "RP", td->pitchers[i].name);
        text_draw(6, y, buf, COL_WHITE);
        int v[6] = {0, p.h, p.r, p.bb, p.k, p.pitches};
        snprintf(buf, sizeof(buf), "%d.%d", p.outs / 3, p.outs % 3);
        text_right(199, y, buf, COL_WHITE);
        for (int k = 1; k < 6; k++) {
            snprintf(buf, sizeof(buf), "%d", v[k]);
            text_right(199 + k * 21, y, buf, COL_WHITE);
        }
        y += 10;
    }
    text_center(160, 226, "LEFT/RIGHT: TEAM   ENTER: CONTINUE", COL_GRAY, FONT_NORMAL, 1, false);
}

void scoreboard_update_texture(const RulesState *r, const int teams[2], bool live) {
    uint16_t *px = stadium_scoreboard_pixels();
    if (!px) return;
    RenderTarget tex = {px, 0, 128, 32};
    const RenderTarget *prev = rast_target();
    rast_set_target(&tex);
    rast_fill_rect(0, 0, 128, 32, rgb565(12, 20, 16));
    rast_fill_rect(0, 0, 128, 1, rgb565(60, 70, 60));
    char buf[8];
    int first = first_shown_inning(r);
    for (int i = 0; i < 9; i++) {
        snprintf(buf, sizeof(buf), "%d", (first + i) % 10);
        text_draw(16 + i * 8, 2, buf, rgb565(250, 200, 60), FONT_SMALL);
    }
    text_draw(91, 2, "R", rgb565(250, 200, 60), FONT_SMALL);
    text_draw(103, 2, "H", rgb565(250, 200, 60), FONT_SMALL);
    text_draw(115, 2, "E", rgb565(250, 200, 60), FONT_SMALL);
    for (int t = 0; t < 2; t++) {
        int y = 10 + t * 8;
        text_draw(1, y, team_get(teams[t])->abbr, COL_WHITE, FONT_SMALL);
        for (int i = 0; i < 9; i++) {
            int inn = first + i;
            if (inn > r->inning || (inn == r->inning && t == 1 && r->half == 0)) continue;
            snprintf(buf, sizeof(buf), "%d", r->lineRuns[t][inn - 1] % 10);
            text_draw(16 + i * 8, y, buf, COL_WHITE, FONT_SMALL);
        }
        int v[3] = {r->score[t], r->hits[t], r->errors[t]};
        for (int k = 0; k < 3; k++) {
            snprintf(buf, sizeof(buf), "%d", v[k]);
            int w = text_width(buf, FONT_SMALL);
            text_draw(93 + k * 12 - w / 2, y, buf, k == 0 ? rgb565(255, 230, 80) : COL_WHITE, FONT_SMALL);
        }
    }
    if (live) {
        snprintf(buf, sizeof(buf), "B%d", r->balls);
        text_draw(16, 26, buf, rgb565(90, 230, 90), FONT_SMALL);
        snprintf(buf, sizeof(buf), "S%d", r->strikes);
        text_draw(36, 26, buf, rgb565(240, 80, 60), FONT_SMALL);
        snprintf(buf, sizeof(buf), "O%d", r->outs);
        text_draw(56, 26, buf, rgb565(250, 200, 60), FONT_SMALL);
    }
    text_draw(80, 26, "RD9", rgb565(110, 140, 200), FONT_SMALL);
    rast_set_target(prev);
    stadium_scoreboard_dirty();
}
