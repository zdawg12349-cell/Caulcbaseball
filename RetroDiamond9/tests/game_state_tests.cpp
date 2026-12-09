// RETRO DIAMOND 9 - game state / integration tests
// Full games are simulated headless through the same game_step() the
// calculator runs; user-controlled games are driven by a scripted "player"
// that presses keys through the real input layer.
#include "test_framework.h"
#include "gameplay/game_state.h"
#include "platform/input.h"
#include "platform/nspire_platform.h"
#include "engine/renderer.h"
#include "entities/stadium.h"
#include <stdio.h>
#include <string.h>

static const long kMaxSteps = 60L * 60 * 120;   // 2 simulated hours: far beyond any real game

static GameConfig cfg_for(int mode, int away, int home, int diff, uint32_t seed) {
    GameConfig c;
    memset(&c, 0, sizeof(c));
    c.mode = mode;
    c.team[0] = away;
    c.team[1] = home;
    c.difficulty = diff;
    c.innings = 9;
    c.seed = seed;
    c.fieldAssist = true;
    c.autoRun = true;
    c.derbyOuts = 5;
    return c;
}

struct PlayWatch {
    int livePlays, timeouts;
    float lastLive;
    int prev;
};

static void watch(PlayWatch *w) {
    if (g.phase == PH_LIVE) {
        if (w->prev != PH_LIVE) w->livePlays++;
        w->lastLive = g.playTime;
    }
    if (w->prev == PH_LIVE && g.phase != PH_LIVE && w->lastLive > 24.9f) w->timeouts++;
    w->prev = g.phase;
}

static long run_cpu_game(const GameConfig *c, PlayWatch *w) {
    input_host_set(0);
    game_init(c);
    memset(w, 0, sizeof(*w));
    w->prev = g.phase;
    long s = 0;
    while (!game_over() && s < kMaxSteps) {
        input_poll();
        game_step(SIM_DT);
        input_end_step();
        watch(w);
        s++;
    }
    return s;
}

static void check_box_score_consistency(void) {
    const RulesState *r = &g.rules;
    for (int t = 0; t < 2; t++) {
        int lineSum = 0;
        for (int i = 0; i < MAX_INNINGS; i++) lineSum += r->lineRuns[t][i];
        CHECK_EQ(lineSum, r->score[t]);
        int h = 0, runs = 0;
        for (int i = 0; i < LINEUP; i++) {
            h += r->bat[t][i].h;
            runs += r->bat[t][i].r;
            CHECK(r->bat[t][i].h <= r->bat[t][i].ab);
            CHECK(r->bat[t][i].hr <= r->bat[t][i].h);
        }
        CHECK_EQ(h, r->hits[t]);
        CHECK_EQ(runs, r->score[t]);
    }
    // the fielding team of each half recorded its outs
    int outsHome = 0, outsAway = 0;
    for (int p = 0; p < 3; p++) {
        outsHome += r->pit[1][p].outs;
        outsAway += r->pit[0][p].outs;
    }
    CHECK(outsHome >= 3 * (r->maxInnings - 1));   // home pitched at least 8 full innings
    CHECK(outsAway >= 3 * (r->maxInnings - 1));
}

TEST(game_cpu_games_complete_on_all_difficulties) {
    test_engine_init();
    for (int diff = 0; diff < 3; diff++) {
        for (int i = 0; i < 3; i++) {
            GameConfig c = cfg_for(MODE_EXHIBITION, (i * 3 + diff) % 8, (i * 3 + diff + 5) % 8, diff, 4242 + diff * 31 + i);
            PlayWatch w;
            long steps = run_cpu_game(&c, &w);
            CHECK(game_over());
            CHECK(steps < kMaxSteps);
            CHECK_EQ(w.timeouts, 0);
            CHECK(w.livePlays > 20);
            CHECK(g.rules.winner == TEAM_AWAY || g.rules.winner == TEAM_HOME);
            CHECK(g.rules.score[g.rules.winner] > g.rules.score[1 - g.rules.winner]);
            CHECK(g.rules.inning >= 9);
            check_box_score_consistency();
        }
    }
}

TEST(game_simulation_is_deterministic) {
    test_engine_init();
    GameConfig c = cfg_for(MODE_EXHIBITION, 2, 6, DIFF_NORMAL, 777);
    PlayWatch w;
    long s1 = run_cpu_game(&c, &w);
    int a0 = g.rules.score[0], a1 = g.rules.score[1], h0 = g.rules.hits[0], h1 = g.rules.hits[1];
    long s2 = run_cpu_game(&c, &w);
    CHECK_EQ(s1, s2);
    CHECK_EQ(g.rules.score[0], a0);
    CHECK_EQ(g.rules.score[1], a1);
    CHECK_EQ(g.rules.hits[0], h0);
    CHECK_EQ(g.rules.hits[1], h1);
}

TEST(game_statistics_are_baseball_like) {
    test_engine_init();
    int games = 16, runs = 0, hits = 0, ab = 0, k = 0, bb = 0, hr = 0, pitches = 0;
    for (int i = 0; i < games; i++) {
        GameConfig c = cfg_for(MODE_EXHIBITION, i % 8, (i + 3) % 8, DIFF_NORMAL, 9000 + i);
        PlayWatch w;
        run_cpu_game(&c, &w);
        for (int t = 0; t < 2; t++) {
            runs += g.rules.score[t];
            for (int j = 0; j < 9; j++) {
                hits += g.rules.bat[t][j].h;
                ab += g.rules.bat[t][j].ab;
                k += g.rules.bat[t][j].k;
                bb += g.rules.bat[t][j].bb;
                hr += g.rules.bat[t][j].hr;
            }
            for (int j = 0; j < 3; j++) pitches += g.rules.pit[t][j].pitches;
        }
    }
    double teamGames = games * 2.0;
    printf("[runs/tm %.2f AVG %.3f K %.1f BB %.1f HR %.2f pitches/game %.0f] ", runs / teamGames, (double)hits / ab,
           k / teamGames, bb / teamGames, hr / teamGames, (double)pitches / games);
    CHECK_RANGE(runs / teamGames, 2.0, 7.0);
    CHECK_RANGE((double)hits / ab, 0.200, 0.320);
    CHECK_RANGE(k / teamGames, 4.0, 13.0);
    CHECK_RANGE(bb / teamGames, 1.0, 6.0);
    CHECK_RANGE(hr / teamGames, 0.3, 2.5);
    CHECK_RANGE((double)pitches / games, 120.0, 360.0);
}

TEST(game_difficulty_changes_outcomes) {
    test_engine_init();
    // Easy CPU fielders make more errors than Hard ones over the same seeds
    int errs[3] = {0, 0, 0};
    for (int diff = 0; diff < 3; diff += 2) {
        for (int i = 0; i < 10; i++) {
            GameConfig c = cfg_for(MODE_EXHIBITION, i % 8, (i + 1) % 8, diff, 500 + i);
            PlayWatch w;
            run_cpu_game(&c, &w);
            errs[diff] += g.rules.errors[0] + g.rules.errors[1];
        }
    }
    CHECK(errs[0] > errs[2]);
    const DiffParams *e = diff_params(DIFF_EASY), *n = diff_params(DIFF_NORMAL), *h = diff_params(DIFF_HARD);
    CHECK(e->fielderReact > n->fielderReact && n->fielderReact > h->fielderReact);
    CHECK(e->userWindow > n->userWindow && n->userWindow > h->userWindow);
    CHECK(e->cpuControl > h->cpuControl);   // larger = wilder CPU pitchers on Easy
}

// ---------------------------------------------------------------- scripted user
static uint32_t s_prevMask = 0;

static uint32_t press_once(int btn) {
    // only produce a press edge if the button was up last frame
    return (s_prevMask & BIT(btn)) ? 0 : BIT(btn);
}

static uint32_t bot_input(bool swingAtStrikesOnly) {
    uint32_t m = 0;
    if (g.phase == PH_PREPITCH && g.userPitching && g.phaseTime > 0.5f) {
        if (g.phaseTime < 0.6f) m |= press_once(BTN_1 + (int)(g.phaseTime * 1000) % 3);   // choose a pitch
        else m |= press_once(BTN_A);
    }
    if (g.phase == PH_WINDUP && g.userPitching && !g.meterStopped && g.meterPos >= 0.86f) m |= press_once(BTN_A);
    if (g.phase == PH_PITCH && g.userBatting && !g.swing.started && (g.pitch.strike || !swingAtStrikesOnly)) {
        if (g.phaseTime + SIM_DT >= g.pitch.contactTime - 0.20f) m |= press_once(BTN_A);
    }
    return m;
}

static long run_user_game(GameConfig *c, PlayWatch *w, int *userSwings, int *userPitches) {
    game_init(c);
    memset(w, 0, sizeof(*w));
    w->prev = g.phase;
    s_prevMask = 0;
    long s = 0;
    int prevPhase = g.phase;
    *userSwings = *userPitches = 0;
    while (!game_over() && s < kMaxSteps) {
        uint32_t m = bot_input(true);
        input_host_set(m);
        input_poll();
        game_step(SIM_DT);
        input_end_step();
        plat_host_advance(PLAT_TICK_HZ / 60);
        s_prevMask = m;
        if (prevPhase == PH_PITCH && g.phase != PH_PITCH) {
            if (g.userBatting && g.lastPitchSwing) (*userSwings)++;
            if (g.userPitching) (*userPitches)++;
        }
        prevPhase = g.phase;
        watch(w);
        s++;
    }
    input_host_set(0);
    return s;
}

TEST(game_user_controlled_game_completes) {
    test_engine_init();
    GameConfig c = cfg_for(MODE_EXHIBITION, 0, 1, DIFF_NORMAL, 31337);
    c.user[0] = true;    // user bats in the top half and pitches/fields in the bottom
    PlayWatch w;
    int swings, pitches;
    long steps = run_user_game(&c, &w, &swings, &pitches);
    CHECK(game_over());
    CHECK(steps < kMaxSteps);
    CHECK_EQ(w.timeouts, 0);
    CHECK(swings > 10);
    CHECK(pitches > 60);
    check_box_score_consistency();
}

TEST(game_user_vs_user_both_sides) {
    test_engine_init();
    GameConfig c = cfg_for(MODE_EXHIBITION, 4, 5, DIFF_HARD, 2024);
    c.user[0] = c.user[1] = true;
    c.innings = 3;
    PlayWatch w;
    int swings, pitches;
    long steps = run_user_game(&c, &w, &swings, &pitches);
    CHECK(game_over());
    CHECK(steps < kMaxSteps);
    CHECK(g.rules.inning >= 3);
}

TEST(game_home_run_derby_ends_after_outs) {
    test_engine_init();
    GameConfig c = cfg_for(MODE_HR_DERBY, 0, 1, DIFF_NORMAL, 99);
    c.batterSlot = 3;
    c.derbyOuts = 4;
    game_init(&c);
    s_prevMask = 0;
    long s = 0;
    while (!(g.modeDone && g.phase == PH_GAME_OVER) && s < 60L * 60 * 20) {
        uint32_t m = bot_input(false);
        input_host_set(m);
        input_poll();
        game_step(SIM_DT);
        input_end_step();
        s_prevMask = m;
        s++;
    }
    input_host_set(0);
    CHECK(g.modeDone);
    CHECK_EQ(g.prac.derbyOuts, 4);
    CHECK(g.prac.swings >= 4);
    CHECK(g.prac.derbyHR >= 0);
    if (g.prac.derbyHR > 0) CHECK(g.prac.longest > 300.0f);
}

TEST(game_batting_practice_tracks_contact) {
    test_engine_init();
    GameConfig c = cfg_for(MODE_BAT_PRACTICE, 2, 3, DIFF_EASY, 5);
    c.batterSlot = 2;
    game_init(&c);
    s_prevMask = 0;
    for (long s = 0; s < 60L * 180; s++) {
        uint32_t m = bot_input(false);
        input_host_set(m);
        input_poll();
        game_step(SIM_DT);
        input_end_step();
        s_prevMask = m;
    }
    input_host_set(0);
    CHECK(g.prac.swings > 10);
    CHECK(g.prac.contacts > 3);
    CHECK(g.prac.contacts <= g.prac.swings);
    CHECK(!game_over());   // practice never ends on its own
    if (g.prac.lastValid) CHECK_RANGE(g.prac.lastExit, 20.0f, 125.0f);
}

TEST(game_pitching_practice_counts_pitches) {
    test_engine_init();
    GameConfig c = cfg_for(MODE_PITCH_PRACTICE, 3, 4, DIFF_NORMAL, 8);
    c.pitcherIdx = 1;
    game_init(&c);
    s_prevMask = 0;
    for (long s = 0; s < 60L * 240; s++) {
        uint32_t m = bot_input(false);
        input_host_set(m);
        input_poll();
        game_step(SIM_DT);
        input_end_step();
        s_prevMask = m;
    }
    input_host_set(0);
    int thrown = g.prac.strikes + g.prac.balls;
    CHECK(thrown > 20);
    CHECK(g.rules.curPitcher[1] == 1);   // the chosen reliever is on the mound
    CHECK(g.rules.pit[1][1].pitches > 20);
}

TEST(game_restart_resets_state) {
    test_engine_init();
    GameConfig c = cfg_for(MODE_EXHIBITION, 1, 2, DIFF_NORMAL, 3);
    PlayWatch w;
    run_cpu_game(&c, &w);
    CHECK(game_over());
    game_restart();
    CHECK(!game_over());
    CHECK_EQ(g.rules.inning, 1);
    CHECK_EQ(g.rules.score[0] + g.rules.score[1], 0);
    CHECK_EQ(g.cfg.team[0], 1);
    CHECK_EQ(g.cfg.team[1], 2);
}

TEST(game_teams_have_valid_rosters) {
    CHECK_EQ(team_count(), 8);
    for (int t = 0; t < team_count(); t++) {
        const TeamData *d = team_get(t);
        CHECK(d->abbr && d->city && d->name);
        int posSeen = 0;
        for (int i = 0; i < 9; i++) {
            const PlayerData &p = d->batters[i];
            CHECK_RANGE(p.pos, 1, 9);
            posSeen |= 1 << p.pos;
            CHECK_RANGE(p.contact, 1, 99);
            CHECK_RANGE(p.power, 1, 99);
            CHECK_RANGE(p.speed, 1, 99);
        }
        CHECK_EQ(posSeen, 0x3FE);   // every position 1..9 exactly covered
        for (int i = 0; i < 3; i++) {
            CHECK_RANGE(d->pitchers[i].velocity, 1, 99);
            CHECK_RANGE(d->pitchers[i].control, 1, 99);
        }
        CHECK_RANGE(team_rating_overall(t), 30, 99);
    }
    // ratings actually differ between clubs
    int lo = 99, hi = 0;
    for (int t = 0; t < 8; t++) {
        int r = team_rating_batting(t);
        if (r < lo) lo = r;
        if (r > hi) hi = r;
    }
    CHECK(hi - lo >= 3);
}

TEST(game_control_option_alt_action_key) {
    input_init();
    input_set_alt_action(false);
    input_host_set(BIT(BTN_5));
    input_poll();
    CHECK(btn_pressed(BTN_5));
    CHECK(!btn_pressed(BTN_A));
    input_end_step();
    input_host_set(0);
    input_poll();
    input_end_step();
    input_set_alt_action(true);
    input_host_set(BIT(BTN_5));
    input_poll();
    CHECK(btn_pressed(BTN_A));     // 5 now also works as ENTER
    input_end_step();
    input_host_set(0);
    input_poll();
    input_end_step();
    input_set_alt_action(false);
}

TEST(game_control_option_field_relative_arrows_complete_game) {
    test_engine_init();
    GameConfig c = cfg_for(MODE_EXHIBITION, 6, 7, DIFF_NORMAL, 4040);
    c.user[1] = true;
    c.fieldArrows = true;
    c.innings = 3;
    PlayWatch w;
    int swings, pitches;
    long steps = run_user_game(&c, &w, &swings, &pitches);
    CHECK(game_over());
    CHECK(steps < kMaxSteps);
    CHECK_EQ(w.timeouts, 0);
}

// ---------------------------------------------------------------- outs and runners on screen
// Every out on the bases must come from a real fielding play, checked at the
// step it happens: a fly caught before it landed (batter), or a fielder
// holding the ball at the bag a forced runner is going to, on the runner
// (tag), or at the base a runner had to retouch.
struct OutAudit {
    int outs, earned, batterOuts;
    int prevState[MAX_RUNNERS];
};

static void audit_outs(OutAudit *a) {
    for (int i = 0; i < MAX_RUNNERS; i++) {
        const Runner *r = &g.run[i];
        if (a->prevState[i] == RS_ACTIVE && r->state == RS_OUT) {
            a->outs++;
            if (i == 0) a->batterOuts++;
            bool ok = (i == 0 && g.caughtFly);
            if (g.holder >= 0) {
                Vec3f h = g.f[g.holder].ent.pos;
                const float slack = 1.5f;   // the fielder may move a step after the out
                if (v3dist2d(h, kBasePos[(r->startBase + 1) & 3]) <= 2.8f + slack && r->path < r->startBase + 1.0f)
                    ok = true;   // force
                if (v3dist2d(h, runner_path_pos(r->path)) <= 3.2f + slack) ok = true;   // tag
                if (v3dist2d(h, kBasePos[r->startBase & 3]) <= 2.8f + slack) ok = true;  // retouch appeal
            }
            if (ok) a->earned++;
        }
        a->prevState[i] = r->state;
    }
}

TEST(game_outs_only_from_catches_tags_and_throws) {
    test_engine_init();
    // home run derby: nothing is an out unless the fielders make the play
    GameConfig c = cfg_for(MODE_HR_DERBY, 0, 1, DIFF_NORMAL, 4321);
    c.batterSlot = 3;
    c.derbyOuts = 6;
    game_init(&c);
    s_prevMask = 0;
    OutAudit a;
    memset(&a, 0, sizeof(a));
    int livePlays = 0, prevPhase = g.phase, misses = 0;
    for (long s = 0; s < 60L * 60 * 30 && !(g.modeDone && g.phase == PH_GAME_OVER); s++) {
        uint32_t m = bot_input(false);
        input_host_set(m);
        input_poll();
        int outsBefore = g.prac.derbyOuts;
        game_step(SIM_DT);
        input_end_step();
        s_prevMask = m;
        audit_outs(&a);
        if (g.phase == PH_LIVE && prevPhase != PH_LIVE) livePlays++;
        if (prevPhase == PH_PITCH && g.phase == PH_PITCH_END && g.lastPitchSwing) {
            misses++;
            CHECK_EQ(g.prac.derbyOuts, outsBefore);   // a miss is not an out
        }
        prevPhase = g.phase;
    }
    input_host_set(0);
    CHECK(g.modeDone);
    CHECK(livePlays > 6);
    CHECK_EQ(g.prac.derbyOuts, 6);
    CHECK_EQ(a.batterOuts, 6);          // each derby out is the batter really put out
    CHECK_EQ(a.earned, a.outs);
    printf("[derby: %d plays, %d outs, %d HR, %d safe, %d misses] ", livePlays, a.outs, g.prac.derbyHR, g.prac.hits - g.prac.derbyHR,
           misses);

    // a CPU exhibition game: every out on the bases, all game long
    GameConfig e = cfg_for(MODE_EXHIBITION, 3, 5, DIFF_NORMAL, 8080);
    input_host_set(0);
    game_init(&e);
    memset(&a, 0, sizeof(a));
    for (long s = 0; s < kMaxSteps && !game_over(); s++) {
        input_poll();
        game_step(SIM_DT);
        input_end_step();
        audit_outs(&a);
    }
    CHECK(game_over());
    CHECK(a.outs > 20);
    CHECK_EQ(a.earned, a.outs);
    printf("[game: %d outs on the bases] ", a.outs);
}

// During a ball in play the camera keeps every runner on screen (after it has
// had a moment to move there from the batting view).
TEST(game_play_camera_keeps_runners_on_screen) {
    test_engine_init();
    static uint16_t col[320 * 240];
    static int32_t dep[320 * 240];
    RenderTarget rt = {col, dep, 320, 240};
    GameConfig e = cfg_for(MODE_EXHIBITION, 1, 6, DIFF_NORMAL, 6060);
    input_host_set(0);
    game_init(&e);
    long checked = 0, onScreen = 0;
    float liveFor = 0;
    for (long s = 0; s < kMaxSteps && !game_over(); s++) {
        input_poll();
        game_step(SIM_DT);
        input_end_step();
        liveFor = g.phase == PH_LIVE ? liveFor + SIM_DT : 0.0f;
        if (liveFor < 1.0f || g.homeRun || g.camMode != CAM_AUTO) continue;
        r_begin(&g.cam, &rt);
        for (int i = 0; i < MAX_RUNNERS; i++) {
            const Runner *r = &g.run[i];
            if (r->state != RS_ACTIVE) continue;
            checked++;
            int x, y;
            if (r->ent.visible && r_project(v3add(r->ent.pos, v3(0, 3.0f, 0)), &x, &y) && x >= 0 && x < 320 && y >= 0 &&
                y < 240)
                onScreen++;
        }
    }
    CHECK(game_over());
    CHECK(checked > 1000);
    printf("[%ld of %ld runner frames on screen] ", onScreen, checked);
    CHECK(onScreen * 100 >= checked * 99);
}
