// RETRO DIAMOND 9 - menus.cpp
// Menus and screen flow (title, main menu, setup screens, teams, settings,
// statistics, controls, pause/bullpen/box score, final screens, benchmark).
#include "menus.h"
#include "text.h"
#include "hud.h"
#include "scene.h"
#include "scoreboard.h"
#include "../engine/renderer.h"
#include "../entities/stadium.h"
#include "../gameplay/game_state.h"
#include "../platform/input.h"
#include "../platform/nspire_platform.h"
#include "../system/save.h"
#include <stdio.h>
#include <string.h>

static int s_screen = SCR_TITLE;
static int s_back = SCR_MAIN;        // where CONTROLS / BOX return to
static int s_sel = 0;
static float s_time = 0;
static bool s_quit = false;
static bool s_inGame = false;        // a game is loaded (pause/box reachable)

// setup state
static int s_setupMode = MODE_EXHIBITION;
static int s_away = 0, s_home = 1, s_userSide = 1, s_innings = 9, s_diff = 1;
static int s_modeTeam = 0, s_modeOpp = 1, s_modeSlot = 3, s_modePitcher = 0, s_derbyOuts = 10;
static int s_teamView = 0;
static int s_boxSide = 0;
static bool s_statsRecorded = false;
static float s_gameOverTime = 0;
static uint32_t s_boardHash = 0xFFFFFFFFu;

// benchmark
static int s_benchFrames = 0;
static float s_benchSum = 0, s_benchMin = 1e9f, s_benchMax = 0, s_benchRender = 0;
static float s_benchTime = 0;
static int s_benchQuality = 1;

static const char *kDiffNames[3] = {"EASY", "NORMAL", "HARD"};
static const char *kQualNames[3] = {"LOW", "MEDIUM", "HIGH"};
static const char *kSideNames[4] = {"AWAY TEAM", "HOME TEAM", "BOTH TEAMS", "NONE (WATCH)"};
static const char *kCapNames[3] = {"30 FPS", "60 FPS", "UNCAPPED"};

static int s_mainSel = 0;              // main menu remembers its cursor

static void go(int scr) {
    if (s_screen == SCR_MAIN) s_mainSel = s_sel;
    s_screen = scr;
    s_sel = scr == SCR_MAIN ? s_mainSel : 0;
}

void app_goto(int screen) { go(screen); }
int app_screen(void) { return s_screen; }
bool app_quit(void) { return s_quit; }

int app_frame_cap(void) {
    if (s_screen == SCR_BENCH) return 0;
    return g_settings.frameCap == 0 ? 30 : (g_settings.frameCap == 1 ? 60 : 0);
}

void app_apply_settings(void) {
    r_set_quality(g_settings.quality);
    input_set_alt_action(g_settings.altAction != 0);
}

void app_init(void) {
    save_load();
    app_apply_settings();
    s_away = g_settings.lastAway;
    s_home = g_settings.lastHome;
    if (s_home == s_away) s_home = (s_away + 1) % TEAM_COUNT;
    s_userSide = g_settings.userSide;
    s_innings = g_settings.innings;
    s_diff = g_settings.difficulty;
    s_derbyOuts = g_settings.derbyOuts;
    s_screen = SCR_TITLE;
}

// ---------------------------------------------------------------- list helpers
static int list_nav(int n) {
    if (btn_repeat(BTN_UP)) s_sel = (s_sel + n - 1) % n;
    if (btn_repeat(BTN_DOWN)) s_sel = (s_sel + 1) % n;
    return s_sel;
}

static int lr(void) {
    if (btn_repeat(BTN_LEFT)) return -1;
    if (btn_repeat(BTN_RIGHT)) return 1;
    return 0;
}

static int wrapi(int v, int n) { return ((v % n) + n) % n; }

static void draw_menu_item(int x, int y, int w, const char *label, const char *value, bool sel, int h = 15) {
    if (sel) {
        rast_fill_rect(x, y, w, h, rgb565(28, 64, 140));
        rast_fill_rect(x, y, 3, h, COL_GOLD);
    } else {
        rast_tint_rect(x, y, w, h, COL_PANEL, 160);
    }
    int ty = y + (h - 7) / 2;
    text_draw(x + 8, ty, label, sel ? COL_WHITE : rgb565(200, 206, 220));
    if (value) {
        char buf[40];
        snprintf(buf, sizeof(buf), sel ? "} %s {" : "%s", value);
        text_right(x + w - 6, ty, buf, sel ? COL_YELLOW : COL_SKY);
    }
}

static void draw_header(const char *title, const char *sub) {
    rast_tint_rect(0, 0, 320, 26, COL_NAVY, 220);
    rast_hline(0, 26, 320, COL_GOLD);
    text_shadow(8, 6, title, COL_WHITE, FONT_NORMAL, 2);
    if (sub) text_right(312, 10, sub, COL_GOLD);
}

static void draw_footer(const char *s) {
    rast_tint_rect(0, 228, 320, 12, COL_NAVY, 220);
    text_center(160, 230, s, COL_GRAY, FONT_SMALL, 1, false);
}

static uint16_t tcol(int t, int which) {
    const TeamData *d = team_get(t);
    const uint8_t *c = which == 0 ? d->jersey : (which == 1 ? d->cap : d->accent);
    return rgb565(c[0], c[1], c[2]);
}

static void rating_bar(int x, int y, const char *label, int v) {
    text_draw(x, y, label, COL_GRAY, FONT_SMALL);
    rast_fill_rect(x + 22, y, 50, 5, rgb565(40, 44, 60));
    uint16_t c = v >= 70 ? COL_GREEN : (v >= 55 ? COL_YELLOW : COL_ORANGE);
    rast_fill_rect(x + 22, y, v / 2, 5, c);
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", v);
    text_draw(x + 76, y, buf, COL_WHITE, FONT_SMALL);
}

static void team_card(int x, int y, int t, const char *tag) {
    const TeamData *d = team_get(t);
    ui_panel(x, y, 104, 74);
    rast_fill_rect(x + 1, y + 1, 102, 14, tcol(t, 1));
    rast_fill_rect(x + 1, y + 1, 4, 14, tcol(t, 0));
    text_draw(x + 8, y + 4, tag, COL_GOLD, FONT_SMALL);
    text_right(x + 100, y + 4, d->abbr, COL_WHITE, FONT_SMALL);
    text_draw(x + 4, y + 19, d->city, COL_WHITE);
    text_draw(x + 4, y + 28, d->name, COL_YELLOW);
    rating_bar(x + 4, y + 39, "OVR", team_rating_overall(t));
    rating_bar(x + 4, y + 47, "BAT", team_rating_batting(t));
    rating_bar(x + 4, y + 55, "PIT", team_rating_pitching(t));
    rating_bar(x + 4, y + 63, "DEF", team_rating_defense(t));
}

// ---------------------------------------------------------------- game start / end
static void start_game_with(GameConfig *c) {
    c->seed = plat_ticks() ^ 0x5DEECE6u ^ (uint32_t)(s_time * 1000.0f);
    c->batMode = g_settings.batMode;
    c->fieldAssist = g_settings.fieldAssist != 0;
    c->autoRun = g_settings.autoRun != 0;
    c->fieldArrows = g_settings.fieldArrows != 0;
    game_init(c);
    s_inGame = true;
    s_statsRecorded = false;
    s_gameOverTime = 0;
    s_boardHash = 0xFFFFFFFFu;
    go(SCR_GAME);
}

static void start_exhibition(void) {
    GameConfig c;
    memset(&c, 0, sizeof(c));
    c.mode = MODE_EXHIBITION;
    c.team[0] = s_away;
    c.team[1] = s_home;
    c.user[0] = s_userSide == 0 || s_userSide == 2;
    c.user[1] = s_userSide == 1 || s_userSide == 2;
    c.difficulty = s_diff;
    c.innings = s_innings;
    g_settings.lastAway = (uint8_t)s_away;
    g_settings.lastHome = (uint8_t)s_home;
    g_settings.userSide = (uint8_t)s_userSide;
    g_settings.innings = (uint8_t)s_innings;
    g_settings.difficulty = (uint8_t)s_diff;
    start_game_with(&c);
}

static void start_mode(void) {
    GameConfig c;
    memset(&c, 0, sizeof(c));
    c.mode = s_setupMode;
    c.difficulty = s_diff;
    c.innings = 9;
    c.derbyOuts = s_derbyOuts;
    if (s_setupMode == MODE_PITCH_PRACTICE) {
        c.team[0] = s_modeOpp;    // CPU bats
        c.team[1] = s_modeTeam;   // user pitches
        c.pitcherIdx = s_modePitcher;
    } else {
        c.team[0] = s_modeTeam;   // user bats
        c.team[1] = s_modeOpp;
        c.batterSlot = s_modeSlot;
    }
    g_settings.derbyOuts = (uint8_t)s_derbyOuts;
    start_game_with(&c);
}

void app_start_demo_game(int quality) {
    GameConfig c;
    memset(&c, 0, sizeof(c));
    c.mode = MODE_EXHIBITION;
    c.team[0] = 0;
    c.team[1] = 1;
    c.difficulty = DIFF_NORMAL;
    c.innings = 9;
    c.fieldAssist = true;
    c.autoRun = true;
    c.seed = 777;
    r_set_quality(quality);
    game_init(&c);
    s_inGame = true;
}

static void record_career(void) {
    if (s_statsRecorded) return;
    s_statsRecorded = true;
    CareerStats *st = &g_stats;
    if (g.cfg.mode == MODE_EXHIBITION) {
        bool ua = g.cfg.user[0], uh = g.cfg.user[1];
        if (!ua && !uh) return;
        int side = (ua && !uh) ? 0 : 1;
        st->games++;
        int team = g.cfg.team[side];
        st->teamGames[team]++;
        if (ua != uh) {
            if (g.rules.winner == side) {
                st->wins++;
                st->teamWins[team]++;
            } else {
                st->losses++;
            }
        }
        st->runsFor += g.rules.score[side];
        st->runsAgainst += g.rules.score[1 - side];
        for (int s = 0; s < 2; s++) {
            if (!g.cfg.user[s]) continue;
            for (int i = 0; i < 9; i++) {
                const BatterStats &b = g.rules.bat[s][i];
                st->ab += b.ab;
                st->hits += b.h;
                st->homers += b.hr;
                st->rbi += b.rbi;
            }
            for (int p = 0; p < 3; p++) {
                st->strikeoutsPitched += g.rules.pit[s][p].k;
                st->outsPitched += g.rules.pit[s][p].outs;
            }
        }
    } else if (g.cfg.mode == MODE_HR_DERBY) {
        st->derbyRounds++;
        if (g.prac.derbyHR > st->derbyBest) st->derbyBest = (uint16_t)g.prac.derbyHR;
    } else if (g.cfg.mode == MODE_BAT_PRACTICE) {
        st->bpSwings += (uint16_t)g.prac.swings;
        st->bpHomers += (uint16_t)g.prac.homers;
    } else if (g.cfg.mode == MODE_PITCH_PRACTICE) {
        st->ppPitches += (uint16_t)(g.prac.strikes + g.prac.balls);
        st->ppStrikes += (uint16_t)g.prac.strikes;
    }
    if (g.prac.longest > st->longestHomer) st->longestHomer = (uint16_t)g.prac.longest;
    if (g.userLongest > st->longestHomer) st->longestHomer = (uint16_t)g.userLongest;
    if (g.prac.bestExit * 10.0f > st->bestExitVelo10) st->bestExitVelo10 = (uint16_t)(g.prac.bestExit * 10.0f);
    save_write();
}

// ---------------------------------------------------------------- step functions
static void step_title(void) {
    if (btn_pressed(BTN_A)) go(SCR_MAIN);
    if (btn_pressed(BTN_B)) s_quit = true;
}

static const char *kMainItems[] = {"PLAY BALL", "HOME RUN DERBY", "BATTING PRACTICE", "PITCHING PRACTICE", "TEAMS",
                                   "SETTINGS", "STATISTICS", "CONTROLS", "QUIT"};
#define MAIN_N 9

static void step_main(void) {
    list_nav(MAIN_N);
    if (btn_pressed(BTN_B)) go(SCR_TITLE);
    if (!btn_pressed(BTN_A)) return;
    switch (s_sel) {
    case 0: go(SCR_SETUP_GAME); break;
    case 1: s_setupMode = MODE_HR_DERBY; go(SCR_SETUP_MODE); break;
    case 2: s_setupMode = MODE_BAT_PRACTICE; go(SCR_SETUP_MODE); break;
    case 3: s_setupMode = MODE_PITCH_PRACTICE; go(SCR_SETUP_MODE); break;
    case 4: go(SCR_TEAMS); break;
    case 5: go(SCR_SETTINGS); break;
    case 6: go(SCR_STATS); break;
    case 7: s_back = SCR_MAIN; go(SCR_CONTROLS); break;
    default: s_quit = true; break;
    }
}

static void step_setup_game(void) {
    list_nav(6);
    int d = lr();
    switch (s_sel) {
    case 0: if (d) { s_away = wrapi(s_away + d, TEAM_COUNT); if (s_away == s_home) s_away = wrapi(s_away + d, TEAM_COUNT); } break;
    case 1: if (d) { s_home = wrapi(s_home + d, TEAM_COUNT); if (s_home == s_away) s_home = wrapi(s_home + d, TEAM_COUNT); } break;
    case 2: if (d) s_userSide = wrapi(s_userSide + d, 4); break;
    case 3: if (d) { static const int inn[4] = {3, 5, 7, 9}; int i = 0; while (i < 4 && inn[i] != s_innings) i++; s_innings = inn[wrapi(i + d, 4)]; } break;
    case 4: if (d) s_diff = wrapi(s_diff + d, 3); break;
    default: break;
    }
    if (btn_pressed(BTN_A) && s_sel == 5) start_exhibition();
    if (btn_pressed(BTN_B)) go(SCR_MAIN);
}

static int mode_rows(void) { return s_setupMode == MODE_HR_DERBY ? 6 : 5; }

static void step_setup_mode(void) {
    int n = mode_rows();
    list_nav(n);
    int d = lr();
    bool pp = s_setupMode == MODE_PITCH_PRACTICE;
    switch (s_sel) {
    case 0: if (d) { s_modeTeam = wrapi(s_modeTeam + d, TEAM_COUNT); if (s_modeTeam == s_modeOpp) s_modeOpp = wrapi(s_modeOpp + 1, TEAM_COUNT); } break;
    case 1: if (d) { if (pp) s_modePitcher = wrapi(s_modePitcher + d, 3); else s_modeSlot = wrapi(s_modeSlot + d, 9); } break;
    case 2: if (d) { s_modeOpp = wrapi(s_modeOpp + d, TEAM_COUNT); if (s_modeOpp == s_modeTeam) s_modeOpp = wrapi(s_modeOpp + d, TEAM_COUNT); } break;
    case 3: if (d) s_diff = wrapi(s_diff + d, 3); break;
    case 4: if (d && s_setupMode == MODE_HR_DERBY) s_derbyOuts = wrapi(s_derbyOuts - 3 + d, 13) + 3; break;
    default: break;
    }
    if (btn_pressed(BTN_A) && s_sel == n - 1) start_mode();
    if (btn_pressed(BTN_B)) go(SCR_MAIN);
}

static void step_teams(void) {
    int d = lr();
    if (d) s_teamView = wrapi(s_teamView + d, TEAM_COUNT);
    if (btn_pressed(BTN_B) || btn_pressed(BTN_A)) go(SCR_MAIN);
}

enum SettingsRow {
    S_DIFF = 0, S_INNINGS, S_BATMODE, S_ASSIST, S_AUTORUN, S_ARROWS, S_ACTION, S_QUALITY, S_LOWRES, S_FPS, S_CAP,
    S_BENCH, S_RESET, S_BACK, SET_N
};
static void step_settings(void) {
    list_nav(SET_N);
    int d = lr();
    Settings *s = &g_settings;
    switch (s_sel) {
    case S_DIFF: if (d) s->difficulty = (uint8_t)wrapi(s->difficulty + d, 3); s_diff = s->difficulty; break;
    case S_INNINGS: if (d) { static const int inn[4] = {3, 5, 7, 9}; int i = 0; while (i < 4 && inn[i] != s->innings) i++; s->innings = (uint8_t)inn[wrapi(i + d, 4)]; s_innings = s->innings; } break;
    case S_BATMODE: if (d) s->batMode ^= 1; break;
    case S_ASSIST: if (d) s->fieldAssist ^= 1; break;
    case S_AUTORUN: if (d) s->autoRun ^= 1; break;
    case S_ARROWS: if (d) s->fieldArrows ^= 1; break;
    case S_ACTION: if (d) { s->altAction ^= 1; app_apply_settings(); } break;
    case S_QUALITY: if (d) { s->quality = (uint8_t)wrapi(s->quality + d, 3); app_apply_settings(); } break;
    case S_LOWRES: if (d) s->lowRes ^= 1; break;
    case S_FPS: if (d) s->showFps ^= 1; break;
    case S_CAP: if (d) s->frameCap = (uint8_t)wrapi(s->frameCap + d, 3); break;
    default: break;
    }
    if (btn_pressed(BTN_A)) {
        if (s_sel == S_BENCH) {
            // benchmark: CPU vs CPU game for 15 s with full rendering
            s_benchFrames = 0;
            s_benchSum = 0;
            s_benchMin = 1e9f;
            s_benchMax = 0;
            s_benchRender = 0;
            s_benchTime = 0;
            s_benchQuality = g_settings.quality;
            app_start_demo_game(g_settings.quality);
            go(SCR_BENCH);
            return;
        }
        if (s_sel == S_RESET) {
            memset(&g_stats, 0, sizeof(g_stats));
            save_write();
        }
        if (s_sel == S_BACK) {
            save_write();
            go(SCR_MAIN);
        }
    }
    if (btn_pressed(BTN_B)) {
        save_write();
        go(SCR_MAIN);
    }
}

static void step_simple_back(void) {
    if (btn_pressed(BTN_B) || btn_pressed(BTN_A)) go(s_screen == SCR_CONTROLS ? s_back : SCR_MAIN);
}

static void update_board(void) {
    const RulesState *r = &g.rules;
    uint32_t h = (uint32_t)(r->score[0] * 131 + r->score[1] * 7919 + r->inning * 31 + r->half * 17 + r->balls * 3 +
                            r->strikes * 5 + r->outs * 11 + r->hits[0] * 101 + r->hits[1] * 103 + r->errors[0] * 107 +
                            r->errors[1] * 109);
    if (h != s_boardHash) {
        s_boardHash = h;
        scoreboard_update_texture(r, g.cfg.team, true);
    }
}

static void step_game(float dt) {
    if (btn_pressed(BTN_B) && g.phase != PH_GAME_OVER) {
        g.paused = true;
        go(SCR_PAUSE);
        return;
    }
    game_step(dt);
    update_board();
    if (g.cfg.mode == MODE_HR_DERBY && g.modeDone && g.phase == PH_GAME_OVER) {
        record_career();
        go(SCR_MODE_RESULT);
        return;
    }
    if (g.phase == PH_GAME_OVER) {
        s_gameOverTime += dt;
        if (s_gameOverTime > 1.0f && (btn_pressed(BTN_A) || s_gameOverTime > 12.0f)) {
            record_career();
            s_boxSide = 0;
            s_back = SCR_MAIN;
            go(SCR_FINAL);
        }
    }
}

#define PAUSE_N 7
static void step_pause(void) {
    list_nav(PAUSE_N);
    if (btn_pressed(BTN_B)) {
        g.paused = false;
        go(SCR_GAME);
        return;
    }
    if (s_sel == 1) {
        int d = lr();
        if (d) g.camMode = wrapi(g.camMode + d, CAM_MODES);
    }
    if (!btn_pressed(BTN_A)) return;
    switch (s_sel) {
    case 0: g.paused = false; go(SCR_GAME); break;
    case 1: g.camMode = (g.camMode + 1) % CAM_MODES; break;
    case 2: go(SCR_BULLPEN); break;
    case 3: s_boxSide = rules_batting(&g.rules); s_back = SCR_PAUSE; go(SCR_BOX); break;
    case 4: s_back = SCR_PAUSE; go(SCR_CONTROLS); break;
    case 5: game_restart(); s_statsRecorded = false; s_boardHash = 0xFFFFFFFFu; go(SCR_GAME); break;
    default:
        if (g.cfg.mode != MODE_EXHIBITION && g.cfg.mode != MODE_HR_DERBY) record_career();
        s_inGame = false;
        save_write();
        go(SCR_MAIN);
        break;
    }
}

static int bullpen_side(void) {
    // the side whose pitcher the user manages: the user's fielding side, else any user side
    int fs = rules_fielding(&g.rules);
    if (g.cfg.user[fs]) return fs;
    if (g.cfg.user[0]) return 0;
    if (g.cfg.user[1]) return 1;
    return fs;
}

static void step_bullpen(void) {
    list_nav(4);
    if (btn_pressed(BTN_B)) { go(SCR_PAUSE); return; }
    if (btn_pressed(BTN_A)) {
        if (s_sel < 3) {
            int side = bullpen_side();
            if (g.cfg.user[side] && s_sel != g.rules.curPitcher[side]) {
                game_change_pitcher(side, s_sel);
                if (g.phase == PH_PREPITCH) game_place_defense();
            }
        }
        go(SCR_PAUSE);
    }
}

static void step_box(void) {
    if (btn_pressed(BTN_LEFT) || btn_pressed(BTN_RIGHT)) s_boxSide ^= 1;
    if (btn_pressed(BTN_A) || btn_pressed(BTN_B)) {
        if (s_back == SCR_PAUSE) go(SCR_PAUSE);
        else {
            s_inGame = false;
            go(SCR_MAIN);
        }
    }
}

static void step_final(void) {
    if (btn_pressed(BTN_A)) {
        s_boxSide = 0;
        s_back = SCR_MAIN;
        go(SCR_BOX);
    }
    if (btn_pressed(BTN_B)) {
        s_inGame = false;
        go(SCR_MAIN);
    }
}

static void step_bench(float dt) {
    game_step(dt);
    update_board();
    s_benchTime += dt;
    if (s_benchTime > 15.0f || btn_pressed(BTN_B)) go(SCR_BENCH_RESULT);
}

void app_bench_frame(float frameMs, float renderMs) {
    if (s_screen != SCR_BENCH || s_benchTime < 1.0f) return;   // skip warm-up
    s_benchFrames++;
    s_benchSum += frameMs;
    s_benchRender += renderMs;
    if (frameMs < s_benchMin) s_benchMin = frameMs;
    if (frameMs > s_benchMax) s_benchMax = frameMs;
}

void app_step(float dt) {
    s_time += dt;
    switch (s_screen) {
    case SCR_TITLE: step_title(); break;
    case SCR_MAIN: step_main(); break;
    case SCR_SETUP_GAME: step_setup_game(); break;
    case SCR_SETUP_MODE: step_setup_mode(); break;
    case SCR_TEAMS: step_teams(); break;
    case SCR_SETTINGS: step_settings(); break;
    case SCR_STATS: step_simple_back(); break;
    case SCR_CONTROLS: step_simple_back(); break;
    case SCR_GAME: step_game(dt); break;
    case SCR_PAUSE: step_pause(); break;
    case SCR_BULLPEN: step_bullpen(); break;
    case SCR_BOX: step_box(); break;
    case SCR_FINAL: step_final(); break;
    case SCR_MODE_RESULT: if (btn_pressed(BTN_A) || btn_pressed(BTN_B)) { s_inGame = false; go(SCR_MAIN); } break;
    case SCR_BENCH: step_bench(dt); break;
    case SCR_BENCH_RESULT: if (btn_pressed(BTN_A) || btn_pressed(BTN_B)) { s_inGame = false; app_apply_settings(); go(SCR_SETTINGS); s_sel = S_BENCH; } break;
    default: break;
    }
}

// ---------------------------------------------------------------- draw functions
static void draw_title(void) {
    rast_tint_rect(0, 40, 320, 92, COL_NAVY, 150);
    text_center(162, 54, "RETRO", COL_ORANGE, FONT_NORMAL, 3, true);
    text_center(162, 80, "DIAMOND 9", COL_GOLD, FONT_NORMAL, 3, true);
    rast_hline(70, 108, 180, COL_GOLD);
    text_center(160, 114, "3D BASEBALL FOR TI-NSPIRE CX II", COL_WHITE, FONT_NORMAL, 1, true);
    if (((int)(s_time * 2.0f)) & 1) text_center(160, 176, "PRESS ENTER", COL_WHITE, FONT_NORMAL, 2, true);
    text_center(160, 226, "ESC: EXIT", COL_GRAY, FONT_SMALL, 1, true);
}

static void draw_main(void) {
    draw_header("RETRO DIAMOND 9", "MAIN MENU");
    for (int i = 0; i < MAIN_N; i++) draw_menu_item(12, 36 + i * 19, 150, kMainItems[i], 0, i == s_sel);
    static const char *kDesc[MAIN_N] = {
        "FULL 9-INNING EXHIBITION GAME", "HIT AS MANY HOMERS AS YOU CAN", "TIMING PRACTICE VS CPU PITCHING",
        "PITCH TO CPU HITTERS", "BROWSE THE 8 CLUBS", "DIFFICULTY, CONTROLS, GRAPHICS", "YOUR CAREER NUMBERS",
        "KEYPAD REFERENCE", "BACK TO THE CALCULATOR"};
    ui_panel(172, 172, 140, 26);
    text_draw(178, 176, kDesc[s_sel], COL_WHITE, FONT_SMALL);
    char buf[40];
    snprintf(buf, sizeof(buf), "RECORD %d-%d", g_stats.wins, g_stats.losses);
    text_draw(178, 188, buf, COL_GOLD, FONT_SMALL);
    draw_footer("UP/DOWN: SELECT   ENTER: OK   ESC: BACK");
}

static void draw_setup_game(void) {
    draw_header("PLAY BALL", "EXHIBITION");
    char inn[8];
    snprintf(inn, sizeof(inn), "%d", s_innings);
    const char *labels[6] = {"AWAY", "HOME", "YOU CONTROL", "INNINGS", "DIFFICULTY", "PLAY BALL!"};
    const char *vals[6] = {team_get(s_away)->name, team_get(s_home)->name, kSideNames[s_userSide], inn, kDiffNames[s_diff], 0};
    for (int i = 0; i < 6; i++) draw_menu_item(8, 34 + i * 19 + (i == 5 ? 6 : 0), 196, labels[i], vals[i], i == s_sel);
    team_card(210, 32, s_away, "AWAY");
    team_card(210, 110, s_home, "HOME");
    draw_footer("LEFT/RIGHT: CHANGE   ENTER: START   ESC: BACK");
}

static void draw_setup_mode(void) {
    bool pp = s_setupMode == MODE_PITCH_PRACTICE;
    const char *title = s_setupMode == MODE_HR_DERBY ? "HR DERBY" : (pp ? "PITCHING PRAC." : "BATTING PRAC.");
    draw_header(title, 0);
    const TeamData *t = team_get(s_modeTeam);
    char outs[8];
    snprintf(outs, sizeof(outs), "%d", s_derbyOuts);
    const char *person = pp ? t->pitchers[s_modePitcher].name : t->batters[s_modeSlot].name;
    if (!pp && t->batters[s_modeSlot].pos == 1) person = t->pitchers[0].name;
    const char *labels[6] = {"YOUR TEAM", pp ? "PITCHER" : "BATTER", pp ? "HITTERS" : "PITCHING", "DIFFICULTY",
                             s_setupMode == MODE_HR_DERBY ? "OUTS" : "START", "START"};
    const char *vals[6] = {t->name, person, team_get(s_modeOpp)->name, kDiffNames[s_diff],
                           s_setupMode == MODE_HR_DERBY ? outs : 0, 0};
    int n = mode_rows();
    for (int i = 0; i < n; i++) draw_menu_item(8, 34 + i * 19 + (i == n - 1 ? 6 : 0), 196, labels[i], vals[i], i == s_sel);
    // player card
    ui_panel(210, 32, 104, 92);
    if (pp) {
        const PlayerData &p = t->pitchers[s_modePitcher];
        text_draw(214, 36, s_modePitcher == 0 ? "STARTER" : "RELIEVER", COL_GOLD, FONT_SMALL);
        text_draw(214, 46, p.throws ? "THROWS L" : "THROWS R", COL_WHITE, FONT_SMALL);
        rating_bar(214, 58, "VEL", p.velocity);
        rating_bar(214, 68, "CTL", p.control);
        rating_bar(214, 78, "MOV", p.movement);
        rating_bar(214, 88, "STA", p.stamina);
    } else {
        const PlayerData &p = t->batters[s_modeSlot];
        text_draw(214, 36, "HITTER", COL_GOLD, FONT_SMALL);
        text_draw(214, 46, p.bats == 0 ? "BATS R" : (p.bats == 1 ? "BATS L" : "BATS S"), COL_WHITE, FONT_SMALL);
        rating_bar(214, 58, "CON", p.contact);
        rating_bar(214, 68, "POW", p.power);
        rating_bar(214, 78, "EYE", p.eye);
        rating_bar(214, 88, "SPD", p.speed);
    }
    const char *desc = s_setupMode == MODE_HR_DERBY ? "OUT ONLY IF CAUGHT, TAGGED OR THROWN OUT"
                       : pp ? "COUNT, OUTS AND RUNS ARE TRACKED"
                            : "EV, LAUNCH ANGLE AND DISTANCE SHOWN";
    ui_panel(8, 172, 304, 14);
    text_center(160, 176, desc, COL_SKY, FONT_SMALL, 1, false);
    draw_footer("LEFT/RIGHT: CHANGE   ENTER: START   ESC: BACK");
}

static void draw_teams(void) {
    const TeamData *t = team_get(s_teamView);
    rast_tint_rect(0, 0, 320, 240, COL_NAVY, 170);
    rast_fill_rect(0, 0, 320, 30, tcol(s_teamView, 1));
    rast_fill_rect(0, 30, 320, 3, tcol(s_teamView, 0));
    char buf[64];
    snprintf(buf, sizeof(buf), "%s %s", t->city, t->name);
    text_shadow(8, 5, buf, COL_WHITE, FONT_NORMAL, 2);
    snprintf(buf, sizeof(buf), "\"%s\"  STYLE: %s", t->motto, t->style);
    text_draw(8, 21, buf, COL_YELLOW, FONT_SMALL);
    snprintf(buf, sizeof(buf), "%d/%d", s_teamView + 1, TEAM_COUNT);
    text_right(314, 6, buf, COL_WHITE);
    static const char *kPos[10] = {"", "P", "C", "1B", "2B", "3B", "SS", "LF", "CF", "RF"};
    int y = 38;
    text_draw(6, y, "LINEUP", COL_GOLD, FONT_SMALL);
    const char *h[6] = {"CON", "POW", "EYE", "SPD", "FLD", "ARM"};
    for (int k = 0; k < 6; k++) text_right(196 + k * 22, y, h[k], COL_GOLD, FONT_SMALL);
    y += 8;
    for (int i = 0; i < 9; i++) {
        const PlayerData &p = t->batters[i];
        const char *nm = p.pos == 1 ? t->pitchers[0].name : p.name;
        snprintf(buf, sizeof(buf), "%d %-2s %c %s", i + 1, kPos[p.pos], p.bats == 0 ? 'R' : (p.bats == 1 ? 'L' : 'S'), nm);
        text_draw(6, y, buf, COL_WHITE);
        int v[6] = {p.contact, p.power, p.eye, p.speed, p.fielding, p.arm};
        for (int k = 0; k < 6; k++) {
            snprintf(buf, sizeof(buf), "%d", v[k]);
            text_right(196 + k * 22, y, buf, v[k] >= 70 ? COL_GREEN : COL_WHITE);
        }
        y += 10;
    }
    y += 4;
    text_draw(6, y, "PITCHERS", COL_GOLD, FONT_SMALL);
    const char *ph[4] = {"VEL", "CTL", "MOV", "STA"};
    for (int k = 0; k < 4; k++) text_right(240 + k * 22, y, ph[k], COL_GOLD, FONT_SMALL);
    y += 8;
    for (int i = 0; i < 3; i++) {
        const PlayerData &p = t->pitchers[i];
        snprintf(buf, sizeof(buf), "%s %c %s", i == 0 ? "SP" : "RP", p.throws ? 'L' : 'R', p.name);
        text_draw(6, y, buf, COL_WHITE);
        int v[4] = {p.velocity, p.control, p.movement, p.stamina};
        for (int k = 0; k < 4; k++) {
            snprintf(buf, sizeof(buf), "%d", v[k]);
            text_right(240 + k * 22, y, buf, v[k] >= 70 ? COL_GREEN : COL_WHITE);
        }
        y += 10;
    }
    draw_footer("LEFT/RIGHT: TEAM   ESC: BACK");
}

static void draw_settings(void) {
    draw_header("SETTINGS", 0);
    Settings *s = &g_settings;
    char inn[8];
    snprintf(inn, sizeof(inn), "%d", s->innings);
    const char *labels[SET_N] = {"DIFFICULTY", "INNINGS", "BATTING", "FIELD ASSIST", "AUTO RUNNERS",
                                 "FIELDER ARROWS", "ACTION KEY", "GRAPHICS", "LOW-RES MODE", "SHOW FPS", "FRAME CAP",
                                 "RUN BENCHMARK", "RESET STATISTICS", "SAVE & BACK"};
    const char *vals[SET_N] = {kDiffNames[s->difficulty], inn, s->batMode ? "ZONE" : "TIMING",
                               s->fieldAssist ? "ON" : "OFF", s->autoRun ? "ON" : "OFF",
                               s->fieldArrows ? "FIELD" : "CAMERA", s->altAction ? "ENTER + 5" : "ENTER",
                               kQualNames[s->quality], s->lowRes ? "ON" : "OFF", s->showFps ? "ON" : "OFF",
                               kCapNames[s->frameCap], 0, 0, 0};
    for (int i = 0; i < SET_N; i++) draw_menu_item(8, 29 + i * 14, 220, labels[i], vals[i], i == s_sel, 13);
    static const char *kHelp[SET_N] = {
        "CPU SKILL: REACTIONS, CONTROL, ERRORS", "LENGTH OF EXHIBITION GAMES", "TIMING: AUTO AIM / ZONE: CURSOR",
        "AUTO-RUN TO THE BALL, AUTO-THROW", "RUNNERS TAKE EXTRA BASES",
        "CAMERA: UP = AWAY FROM VIEW. FIELD: UP = TO CENTER FIELD", "5 KEY ALSO SWINGS, PITCHES AND CONFIRMS",
        "DETAIL: CROWD, TEXTURES, SKYLINE", "RENDER 3D AT 160X120 (FASTER)", "FRAME RATE COUNTER",
        "LIMIT FRAME RATE (SAVES BATTERY)", "15 S CPU GAME, REPORTS REAL FPS", "CLEAR CAREER STATISTICS",
        "WRITE SETTINGS TO THE SAVE FILE"};
    ui_panel(234, 30, 80, 60);
    // wrap help text into 3 lines of ~19 chars
    const char *h = kHelp[s_sel];
    char line[24];
    int y = 34, n = 0;
    while (*h && y < 84) {
        int len = 0, lastSpace = -1;
        while (h[len] && len < 19) {
            if (h[len] == ' ') lastSpace = len;
            len++;
        }
        if (h[len] && lastSpace > 0) len = lastSpace;
        memcpy(line, h, len);
        line[len] = 0;
        text_draw(238, y, line, COL_WHITE, FONT_SMALL);
        h += len;
        while (*h == ' ') h++;
        y += 8;
        n++;
    }
    text_draw(238, 96, save_status(), COL_GRAY, FONT_SMALL);
    draw_footer("UP/DOWN: SELECT   LEFT/RIGHT: CHANGE   ESC: SAVE+BACK");
}

static void draw_stats(void) {
    draw_header("STATISTICS", "CAREER");
    const CareerStats *s = &g_stats;
    ui_panel(10, 32, 300, 190);
    char buf[64];
    int y = 38;
    auto line = [&](const char *label, const char *val) {
        text_draw(18, y, label, COL_GRAY);
        text_right(300, y, val, COL_WHITE);
        y += 11;
    };
    snprintf(buf, sizeof(buf), "%d", s->games); line("GAMES PLAYED", buf);
    snprintf(buf, sizeof(buf), "%d - %d", s->wins, s->losses); line("WIN - LOSS", buf);
    snprintf(buf, sizeof(buf), "%u - %u", (unsigned)s->runsFor, (unsigned)s->runsAgainst); line("RUNS FOR - AGAINST", buf);
    int avg = s->ab ? (s->hits * 1000 + s->ab / 2) / s->ab : 0;
    snprintf(buf, sizeof(buf), ".%03d (%d-%d)", avg, s->hits, s->ab); line("BATTING AVERAGE", buf);
    snprintf(buf, sizeof(buf), "%d", s->homers); line("HOME RUNS", buf);
    snprintf(buf, sizeof(buf), "%d", s->rbi); line("RUNS BATTED IN", buf);
    snprintf(buf, sizeof(buf), "%d", s->strikeoutsPitched); line("STRIKEOUTS (PITCHING)", buf);
    snprintf(buf, sizeof(buf), "%d.%d", s->outsPitched / 3, s->outsPitched % 3); line("INNINGS PITCHED", buf);
    snprintf(buf, sizeof(buf), "%d HR (%d ROUNDS)", s->derbyBest, s->derbyRounds); line("HR DERBY BEST", buf);
    snprintf(buf, sizeof(buf), "%d FT", s->longestHomer); line("LONGEST HOME RUN", buf);
    snprintf(buf, sizeof(buf), "%d.%d MPH", s->bestExitVelo10 / 10, s->bestExitVelo10 % 10); line("BEST EXIT VELOCITY", buf);
    snprintf(buf, sizeof(buf), "%d HR / %d SWINGS", s->bpHomers, s->bpSwings); line("BATTING PRACTICE", buf);
    int sp = s->ppPitches ? s->ppStrikes * 100 / s->ppPitches : 0;
    snprintf(buf, sizeof(buf), "%d%% STRIKES (%d)", sp, s->ppPitches); line("PITCHING PRACTICE", buf);
    int best = -1, bw = -1;
    for (int t = 0; t < TEAM_COUNT; t++)
        if (s->teamGames[t] > bw) { bw = s->teamGames[t]; best = t; }
    snprintf(buf, sizeof(buf), "%s (%d GP)", bw > 0 ? team_get(best)->name : "-", bw > 0 ? bw : 0); line("FAVORITE TEAM", buf);
    (void)y;
    draw_footer("ESC: BACK");
}

static void draw_controls(void) {
    draw_header("CONTROLS", "KEYPAD");
    ui_panel(6, 30, 308, 196);
    struct L { const char *k, *v; };
    static const L rows[] = {
        {"BATTING", 0},
        {"ENTER", "SWING (TIME IT!)"},
        {"UP / DOWN", "HOLD: LIFT / GROUNDER (TIMING MODE)"},
        {"ARROWS", "MOVE CURSOR (ZONE MODE)"},
        {"CTRL", "HOLD: POWER SWING"},
        {"PITCHING", 0},
        {"1  2  3", "FASTBALL / CURVE / CHANGEUP"},
        {"ARROWS", "AIM LOCATION"},
        {"ENTER x2", "START WINDUP, STOP METER IN GREEN"},
        {"FIELDING", 0},
        {"ARROWS", "MOVE FIELDER (CAMERA-RELATIVE)"},
        {"1 2 3 4/0", "THROW TO 1B / 2B / 3B / HOME"},
        {"ENTER", "SMART THROW     MENU: SWITCH FIELDER"},
        {"RUNNING", 0},
        {"UP / DOWN", "ALL RUNNERS ADVANCE / RETREAT"},
        {"ANYTIME", 0},
        {"TAB", "CHANGE CAMERA      ESC: PAUSE MENU"},
        {"OPTIONS", "SETTINGS: 5 AS ENTER, FIELD ARROWS"},
    };
    int y = 34;
    for (unsigned i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        if (!rows[i].v) {
            text_draw(12, y + 1, rows[i].k, COL_GOLD, FONT_SMALL);
            y += 9;
            continue;
        }
        text_draw(16, y, rows[i].k, COL_YELLOW);
        text_draw(92, y, rows[i].v, COL_WHITE);
        y += 10;
    }
    draw_footer("ESC: BACK");
}

static void draw_pause(void) {
    rast_tint_rect(0, 0, 320, 240, COL_NAVY, 120);
    ui_panel(80, 40, 160, 160);
    text_center(160, 46, "PAUSED", COL_GOLD, FONT_NORMAL, 2, true);
    static const char *kCam[CAM_MODES] = {"AUTO", "BATTER", "PITCHER", "OVERVIEW"};
    const char *labels[PAUSE_N] = {"RESUME", "CAMERA", "BULLPEN", "BOX SCORE", "CONTROLS", "RESTART", "QUIT TO MENU"};
    for (int i = 0; i < PAUSE_N; i++) draw_menu_item(88, 66 + i * 18, 144, labels[i], i == 1 ? kCam[g.camMode] : 0, i == s_sel);
}

static void draw_bullpen(void) {
    rast_tint_rect(0, 0, 320, 240, COL_NAVY, 140);
    ui_panel(40, 40, 240, 120);
    text_center(160, 46, "BULLPEN", COL_GOLD, FONT_NORMAL, 2, true);
    int side = bullpen_side();
    const TeamData *t = team_get(g.cfg.team[side]);
    char buf[48];
    for (int i = 0; i < 3; i++) {
        const PlayerData &p = t->pitchers[i];
        int pc = g.rules.pit[side][i].pitches;
        float fat = pitch_fatigue(&p, pc);
        snprintf(buf, sizeof(buf), "%s%s", i == g.rules.curPitcher[side] ? "* " : "", p.name);
        char v[24];
        snprintf(v, sizeof(v), "PC %d  %s", pc, fat > 0.8f ? "TIRED" : (fat > 0.3f ? "OK" : "FRESH"));
        draw_menu_item(48, 66 + i * 18, 224, buf, v, i == s_sel);
    }
    draw_menu_item(48, 124, 224, "BACK", 0, s_sel == 3);
    if (!g.cfg.user[side]) text_center(160, 146, "(CPU MANAGES THIS BULLPEN)", COL_GRAY, FONT_SMALL, 1, false);
}

static void draw_final(void) {
    rast_tint_rect(0, 30, 320, 140, COL_NAVY, 170);
    text_center(160, 40, "FINAL", COL_GOLD, FONT_NORMAL, 3, true);
    const RulesState *r = &g.rules;
    char buf[48];
    int w = r->winner >= 0 ? r->winner : (r->score[1] >= r->score[0] ? 1 : 0);
    const TeamData *wt = team_get(g.cfg.team[w]);
    snprintf(buf, sizeof(buf), "%s %s WIN %d-%d", wt->city, wt->name, r->score[w], r->score[1 - w]);
    text_center(160, 66, buf, COL_WHITE, FONT_NORMAL, 1, true);
    if (r->inning > r->maxInnings) {
        snprintf(buf, sizeof(buf), "(%d INNINGS)", r->inning);
        text_center(160, 78, buf, COL_SKY, FONT_NORMAL, 1, true);
    }
    scoreboard_draw_line(160, 92, r, g.cfg.team);
    if (g.cfg.user[0] != g.cfg.user[1]) {
        int us = g.cfg.user[0] ? 0 : 1;
        text_center(160, 140, r->winner == us ? "YOU WIN!" : "TOUGH LOSS", r->winner == us ? COL_GREEN : COL_ORANGE,
                    FONT_NORMAL, 2, true);
    }
    draw_footer("ENTER: BOX SCORE   ESC: MAIN MENU");
}

static void draw_mode_result(void) {
    rast_tint_rect(0, 40, 320, 130, COL_NAVY, 190);
    text_center(160, 52, "HOME RUN DERBY", COL_GOLD, FONT_NORMAL, 2, true);
    char buf[48];
    snprintf(buf, sizeof(buf), "%d", g.prac.derbyHR);
    text_center(160, 76, buf, COL_WHITE, FONT_NORMAL, 4, true);
    text_center(160, 108, "HOME RUNS", COL_WHITE, FONT_NORMAL, 1, true);
    snprintf(buf, sizeof(buf), "LONGEST %d FT   BEST EV %d MPH", (int)g.prac.longest, (int)g.prac.bestExit);
    text_center(160, 124, buf, COL_SKY, FONT_NORMAL, 1, true);
    snprintf(buf, sizeof(buf), "PERSONAL BEST: %d", g_stats.derbyBest);
    text_center(160, 140, buf, COL_YELLOW, FONT_NORMAL, 1, true);
    draw_footer("ENTER: MAIN MENU");
}

static void draw_bench_result(void) {
    rast_fill_rect(0, 0, 320, 240, COL_NAVY);
    draw_header("BENCHMARK", plat_is_calculator() ? "MEASURED ON DEVICE" : "HOST BUILD");
    char buf[64];
    int y = 40;
    float avg = s_benchFrames ? s_benchSum / s_benchFrames : 0;
    float rnd = s_benchFrames ? s_benchRender / s_benchFrames : 0;
    snprintf(buf, sizeof(buf), "FRAMES MEASURED  %d", s_benchFrames); text_draw(16, y, buf, COL_WHITE); y += 14;
    snprintf(buf, sizeof(buf), "AVERAGE FPS      %.1f", avg > 0 ? 1000.0f / avg : 0.0f); text_draw(16, y, buf, COL_GOLD, FONT_NORMAL, 1); y += 14;
    snprintf(buf, sizeof(buf), "WORST FRAME      %.1f MS (%.1f FPS)", s_benchMax, s_benchMax > 0 ? 1000.0f / s_benchMax : 0.0f); text_draw(16, y, buf, COL_WHITE); y += 14;
    snprintf(buf, sizeof(buf), "BEST FRAME       %.1f MS", s_benchFrames ? s_benchMin : 0.0f); text_draw(16, y, buf, COL_WHITE); y += 14;
    snprintf(buf, sizeof(buf), "AVG RENDER TIME  %.1f MS", rnd); text_draw(16, y, buf, COL_WHITE); y += 14;
    snprintf(buf, sizeof(buf), "GRAPHICS %s  LOW-RES %s  CAP NONE", kQualNames[s_benchQuality], g_settings.lowRes ? "ON" : "OFF");
    text_draw(16, y, buf, COL_SKY); y += 14;
    if (!plat_timer_ok()) { text_draw(16, y, "WARNING: TIMER NOT VERIFIED", COL_RED); y += 14; }
    text_draw(16, y + 6, "WRITE THESE NUMBERS INTO PERFORMANCE.MD", COL_GRAY, FONT_SMALL);
    draw_footer("ENTER: BACK");
}

void app_render(const RenderTarget *full, const RenderTarget *low, const AppFrameInfo *info) {
    bool lowRes = g_settings.lowRes && low;
    const RenderTarget *rt3d = lowRes ? low : full;
    bool gameView = s_screen == SCR_GAME || s_screen == SCR_PAUSE || s_screen == SCR_BULLPEN || s_screen == SCR_BENCH ||
                    s_screen == SCR_FINAL || s_screen == SCR_MODE_RESULT;
    bool flatScreen = s_screen == SCR_BOX || s_screen == SCR_BENCH_RESULT;
    if (!flatScreen) {
        if (gameView && s_inGame) scene_draw_game(rt3d);
        else scene_draw_flyover(rt3d, s_time);
        if (lowRes) rast_upscale2x(low, (RenderTarget *)full);
    }
    rast_set_target(full);
    int scale = lowRes ? 2 : 1;
    bool showFps = g_settings.showFps != 0;
    switch (s_screen) {
    case SCR_TITLE: draw_title(); break;
    case SCR_MAIN: draw_main(); break;
    case SCR_SETUP_GAME: draw_setup_game(); break;
    case SCR_SETUP_MODE: draw_setup_mode(); break;
    case SCR_TEAMS: draw_teams(); break;
    case SCR_SETTINGS: draw_settings(); break;
    case SCR_STATS: draw_stats(); break;
    case SCR_CONTROLS: draw_controls(); break;
    case SCR_GAME: hud_draw_game(scale, info->fps, showFps); showFps = false; break;
    case SCR_PAUSE: hud_draw_game(scale, info->fps, false); draw_pause(); break;
    case SCR_BULLPEN: draw_bullpen(); break;
    case SCR_BOX: scoreboard_draw_box(&g.rules, g.cfg.team, s_boxSide); break;
    case SCR_FINAL: draw_final(); break;
    case SCR_MODE_RESULT: draw_mode_result(); break;
    case SCR_BENCH: {
        hud_draw_game(scale, info->fps, true);
        showFps = false;
        char buf[32];
        snprintf(buf, sizeof(buf), "BENCHMARK %d S", (int)(15.0f - s_benchTime));
        text_center(160, 40, buf, COL_YELLOW, FONT_NORMAL, 1, true);
        break;
    }
    case SCR_BENCH_RESULT: draw_bench_result(); break;
    default: break;
    }
    if (showFps) hud_draw_fps(info->fps);
}
