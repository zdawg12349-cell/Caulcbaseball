// RETRO DIAMOND 9 - game.cpp
// Game flow state machine: pre-pitch -> windup -> pitch -> (call | live play)
// -> result -> next batter / half inning / game over. Also owns the cameras
// and the special-mode rules (HR Derby, batting/pitching practice).
#include "game.h"
#include "../entities/baseball.h"
#include "../entities/stadium.h"
#include "../platform/input.h"
#include "../platform/nspire_platform.h"
#include <string.h>
#include <stdio.h>

Game g;

static const char *kPhaseNames[] = {"PREPITCH", "WINDUP", "PITCH", "PITCH_END", "LIVE", "RESULT", "INNING_END", "GAME_OVER"};
const char *phase_name(int ph) { return (ph >= 0 && ph <= PH_GAME_OVER) ? kPhaseNames[ph] : "?"; }

int game_batting_team(void) { return g.cfg.team[rules_batting(&g.rules)]; }
int game_fielding_team(void) { return g.cfg.team[rules_fielding(&g.rules)]; }

const PlayerData *game_current_batter(void) {
    int side = rules_batting(&g.rules);
    return team_batter(g.cfg.team[side], g.rules.batter[side], g.rules.curPitcher[side]);
}
const PlayerData *game_current_pitcher(void) {
    int side = rules_fielding(&g.rules);
    return team_fielder(g.cfg.team[side], 1, g.rules.curPitcher[side]);
}
const char *game_batter_name(void) {
    const PlayerData *b = game_current_batter();
    if (b->pos == 1) {
        int side = rules_batting(&g.rules);
        return team_fielder(g.cfg.team[side], 1, g.rules.curPitcher[side])->name;
    }
    return b->name;
}
const char *game_pitcher_name(void) { return game_current_pitcher()->name; }

void game_set_banner(const char *a, const char *b, float t) {
    strncpy(g.banner, a ? a : "", sizeof(g.banner) - 1);
    g.banner[sizeof(g.banner) - 1] = 0;
    strncpy(g.banner2, b ? b : "", sizeof(g.banner2) - 1);
    g.banner2[sizeof(g.banner2) - 1] = 0;
    g.bannerTime = t;
}

void game_add_call(Vec3f pos, bool out) {
    int slot = 0;
    for (int i = 0; i < 4; i++) {
        if (g.calls[i].time <= 0.0f) {
            slot = i;
            break;
        }
        if (g.calls[i].time < g.calls[slot].time) slot = i;   // replace the oldest
    }
    g.calls[slot].pos = pos;
    g.calls[slot].time = 1.6f;
    g.calls[slot].out = out;
}

static void set_feedback(const char *s) {
    strncpy(g.feedback, s, sizeof(g.feedback) - 1);
    g.feedback[sizeof(g.feedback) - 1] = 0;
    g.feedbackTime = 1.4f;
}

static bool counts_rules(void) { return g.cfg.mode == MODE_EXHIBITION || g.cfg.mode == MODE_PITCH_PRACTICE; }
static bool cpu_only(void) { return !g.cfg.user[0] && !g.cfg.user[1]; }

void game_change_pitcher(int side, int idx) {
    if (idx < 0 || idx > 2 || g.rules.curPitcher[side] == idx) return;
    g.rules.curPitcher[side] = idx;
    const PlayerData *pd = &team_get(g.cfg.team[side])->pitchers[idx];
    game_set_banner("PITCHING CHANGE", pd->name, 1.8f);
}

// ---------------------------------------------------------------- set-up helpers
static void setup_batter(void) {
    int side = rules_batting(&g.rules);
    int bt = g.cfg.team[side];
    const PlayerData *b = game_current_batter();
    const PlayerData *p = game_current_pitcher();
    bool lefty = b->bats == 1 || (b->bats == 2 && p->throws == 0);
    g.batterLefty = lefty;
    g.pitcherHand = p->throws == 1 ? -1 : 1;
    Uniform u = team_uniform(bt, side == TEAM_HOME, b->skin);
    Vec3f pos = lefty ? v3(2.6f, 0, 0.7f) : v3(-2.6f, 0, 0.7f);
    float heading = lefty ? -PI_F * 0.5f : PI_F * 0.5f;
    player_init(&g.batter, pos, heading, &u, GEAR_HELMET | GEAR_BAT, lefty, ANIM_BAT_STANCE);
}

static void setup_umpire(void) {
    Uniform u;
    u.jersey = rgb565(30, 34, 44);
    u.pants = rgb565(70, 74, 84);
    u.cap = rgb565(20, 22, 30);
    u.accent = rgb565(20, 22, 30);
    u.skin = uniform_skin(1);
    u.helmet = u.cap;
    player_init(&g.umpire, v3(0.3f, 0, -6.2f), 0.0f, &u, GEAR_UMPIRE | GEAR_CATCHER, false, ANIM_UMPIRE);
}

static void ball_to_pitcher(void) {
    g.ball.mode = BM_HELD;
    g.ballState = BS_HELD;
    g.holder = POS_P;
    g.f[POS_P].hasBall = false;   // not a live-play possession
    g.ball.pos = v3add(g.f[POS_P].ent.pos, v3(0.8f, 3.6f, 0));
    g.showLanding = false;
}

static void enter_phase(int ph) {
    g.phase = ph;
    g.phaseTime = 0.0f;
}

static void start_prepitch(void) {
    g.userBatting = g.cfg.user[rules_batting(&g.rules)];
    g.userPitching = g.cfg.user[rules_fielding(&g.rules)];
    fielding_reset_positions();
    runners_setup_from_bases();
    setup_batter();
    swing_reset(&g.swing);
    ball_to_pitcher();
    g.meterPos = 0;
    g.meterStopped = false;
    g.cpuWillSwing = false;
    g.pitch.release = v3(0, 0, 0);
    g.cpuPitchDelay = cpu_only() ? 0.55f : 0.8f + rng_float(&g.rng) * 0.6f;
    if (g.cfg.mode == MODE_HR_DERBY || g.cfg.mode == MODE_BAT_PRACTICE) g.cpuPitchDelay = 0.9f;
    if (!g.userPitching) g.pciX = 0, g.pciY = 2.5f;
    anim_play(&g.umpire.anim, ANIM_UMPIRE, 0.2f);
    enter_phase(PH_PREPITCH);
}

void game_place_defense(void) { fielding_reset_positions(); }

void game_init(const GameConfig *cfg) {
    baseball_trail_reset();
    memset(&g, 0, sizeof(g));
    g.cfg = *cfg;
    rng_seed(&g.rng, cfg->seed ? cfg->seed : 12345u);
    rules_init(&g.rules, cfg->innings > 0 ? cfg->innings : 9);
    if (g.cfg.mode == MODE_HR_DERBY || g.cfg.mode == MODE_BAT_PRACTICE) {
        g.cfg.user[0] = true;      // user bats (top half forever)
        g.cfg.user[1] = false;
        if (g.cfg.derbyOuts <= 0) g.cfg.derbyOuts = 10;
    } else if (g.cfg.mode == MODE_PITCH_PRACTICE) {
        g.cfg.user[0] = false;     // CPU bats, user pitches
        g.cfg.user[1] = true;
    }
    if (g.cfg.mode == MODE_HR_DERBY || g.cfg.mode == MODE_BAT_PRACTICE)
        g.rules.batter[0] = (g.cfg.batterSlot >= 0 && g.cfg.batterSlot < 9) ? g.cfg.batterSlot : 3;
    if (g.cfg.mode == MODE_PITCH_PRACTICE)
        g.rules.curPitcher[1] = (g.cfg.pitcherIdx >= 0 && g.cfg.pitcherIdx < 3) ? g.cfg.pitcherIdx : 0;
    g.aim = v3(0, 2.5f, PLATE_Z);
    g.pciX = 0;
    g.pciY = 2.5f;
    g.selPitch = PITCH_FB;
    g.camMode = CAM_AUTO;
    camera_init(&g.cam);
    setup_umpire();
    start_prepitch();
    camera_snap(&g.cam);
    g.cam.snapNext = true;
}

void game_restart(void) {
    GameConfig c = g.cfg;
    c.seed = c.seed * 1664525u + 1013904223u;
    game_init(&c);
}

bool game_over(void) { return g.phase == PH_GAME_OVER || g.modeDone; }

// ---------------------------------------------------------------- next batter / half
static void after_plate_appearance(void) {
    if (g.cfg.mode == MODE_HR_DERBY || g.cfg.mode == MODE_BAT_PRACTICE) {
        g.rules.bases[0] = g.rules.bases[1] = g.rules.bases[2] = -1;
        g.rules.outs = 0;
    }
    if (g.cfg.mode == MODE_PITCH_PRACTICE && g.rules.halfOver) {
        // practice "inning": clear and keep going
        g.rules.halfOver = false;
        g.rules.outs = 0;
        g.rules.bases[0] = g.rules.bases[1] = g.rules.bases[2] = -1;
    }
    if (g.rules.gameOver) {
        game_set_banner(g.rules.winner == TEAM_HOME ? "HOME WINS!" : "AWAY WINS!", "FINAL", 4.0f);
        enter_phase(PH_GAME_OVER);
        return;
    }
    if (g.rules.halfOver) {
        enter_phase(PH_INNING_END);
        return;
    }
    if (counts_rules() || g.cfg.mode == MODE_EXHIBITION) rules_next_batter(&g.rules);
    else g.rules.balls = g.rules.strikes = 0;
    ai_manage_pitcher(rules_fielding(&g.rules));
    start_prepitch();
}

// ---------------------------------------------------------------- pitch release
static void release_pitch(void) {
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    int side = rules_fielding(&g.rules);
    const PlayerData *pd = game_current_pitcher();
    int cur = g.rules.curPitcher[side];
    float fat = pitch_fatigue(pd, g.rules.pit[side][cur].pitches);
    int type;
    Vec3f target;
    float extra;
    if (g.userPitching) {
        type = g.selPitch;
        target = g.aim;
        if (!g.meterStopped) g.pitch.meterErr = 2.0f;
        extra = 0.6f + g.pitch.meterErr;
    } else {
        ai_choose_pitch(&type, &target);
        extra = dp->cpuControl;
        if (g.cfg.mode == MODE_HR_DERBY) extra = 0.5f;
        g.pitch.meterErr = 0;
    }
    float ts = g.userBatting ? dp->pitchTimeScale : 1.0f;
    Fielder *P = &g.f[POS_P];
    g.pitch.release = P->ent.handR;
    pitch_setup(&g.pitch, type, target, pd, fat, extra, &g.rng, ts, g.pitcherHand);
    if (g.cfg.mode == MODE_HR_DERBY) {
        // derby lobs: a touch slower
        g.pitch.mph *= 0.92f;
    }
    if (g.userPitching && g.pitch.meterErr < 0.5f) g.pitch.mph += 1.0f;
    ball_launch_pitch(&g.ball, g.pitch.release, g.pitch.vel0, g.pitch.accel);
    g.ballState = BS_PITCH;
    g.holder = -1;
    if (!g.userBatting) ai_batter_decide();
    enter_phase(PH_PITCH);
}

// ---------------------------------------------------------------- contact -> live play
static float carry_distance(Vec3f p, Vec3f v) {
    // open-field carry (same drag as the physics, no fence) for HR distance
    for (int i = 0; i < 900; i++) {
        float sp = v3len(v);
        Vec3f a = v3(-0.00125f * sp * v.x, -GRAVITY - 0.00125f * sp * v.y, -0.00125f * sp * v.z);
        v = v3add(v, v3scale(a, SIM_DT));
        p = v3add(p, v3scale(v, SIM_DT));
        if (p.y <= 0.0f) break;
    }
    return v3len2d(p);
}

static void start_live(Vec3f at, Vec3f vel) {
    g.playTime = 0.0f;
    ball_launch(&g.ball, at, vel);
    g.ballState = BS_BATTED;
    g.airborneSinceContact = true;
    g.fairDecided = false;
    g.fair = false;
    g.caughtFly = false;
    g.homeRun = false;
    g.groundRule = false;
    g.foulBall = false;
    g.outsThisPlay = 0;
    g.playOutsBefore = g.rules.outs;
    g.thirdOutForce = false;
    g.thirdOutTime = 1e9f;
    g.errorOnPlay = false;
    g.batterBaseAtError = 0;
    g.forceOutOnPlay = false;
    g.batterOut = false;
    g.playKind = PK_NONE;
    g.runsScoredPlay = 0;
    g.playEndTimer = 0.0f;
    g.exitMph = g.swing.exitMph;
    g.launchDeg = g.swing.launchDeg;
    g.sprayDeg = g.swing.sprayDeg;
    g.hrDistance = carry_distance(at, vel);
    for (int i = 0; i < 4; i++) g.calls[i].time = 0.0f;
    g.playCamD = 0.0f;
    fielding_on_contact();
    runners_on_contact(g.interceptAir);
    g.batter.visible = false;
    enter_phase(PH_LIVE);
}

// ---------------------------------------------------------------- end of a live play
static void credit_runs_and_bases(int rbiSlot, bool all) {
    int batSide = rules_batting(&g.rules);
    int n = 0;
    for (int i = 0; i < MAX_RUNNERS; i++) {
        Runner *r = &g.run[i];
        bool scored = r->state == RS_SCORED;
        if (all && r->state == RS_ACTIVE) scored = true;
        if (!scored) continue;
        bool valid = true;
        if (!all && g.rules.outs >= 3 && counts_rules()) {
            if (g.thirdOutForce) valid = false;
            else if (r->scoreTime >= g.thirdOutTime) valid = false;
        }
        if (!valid) continue;
        if (counts_rules()) {
            g.rules.bat[batSide][r->slot].r++;
            // walk-off: runs after the winning run don't count (except on a home run)
            if (!g.rules.gameOver || all) rules_runs(&g.rules, 1, rbiSlot);
        }
        n++;
    }
    g.runsScoredPlay = n;
    // remaining runners -> bases
    g.rules.bases[0] = g.rules.bases[1] = g.rules.bases[2] = -1;
    if (all || g.rules.halfOver) return;
    for (int i = 0; i < MAX_RUNNERS; i++) {
        Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE) continue;
        int b = (int)(r->path + 0.5f);
        if (r->path != (float)(int)r->path) b = r->lastSafe;   // timeout mid-path
        if (b < 1) b = 1;
        if (b > 3) b = 3;
        while (b <= 3 && g.rules.bases[b - 1] >= 0) b++;
        if (b <= 3) g.rules.bases[b - 1] = (int8_t)r->slot;
    }
}

static const char *kind_text(int k) {
    switch (k) {
    case PK_SINGLE: return "SINGLE";
    case PK_DOUBLE: return "DOUBLE";
    case PK_TRIPLE: return "TRIPLE";
    case PK_HOMER: return "HOME RUN!";
    case PK_INSIDE_PARK_HR: return "INSIDE-THE-PARK HR!";
    case PK_GROUND_RULE_DOUBLE: return "GROUND-RULE DOUBLE";
    case PK_GROUNDOUT: return "GROUND OUT";
    case PK_FLYOUT: return "FLY OUT";
    case PK_LINEOUT: return "LINE OUT";
    case PK_POPOUT: return "POP OUT";
    case PK_DOUBLE_PLAY: return "DOUBLE PLAY!";
    case PK_TRIPLE_PLAY: return "TRIPLE PLAY!!";
    case PK_FIELDERS_CHOICE: return "FIELDER'S CHOICE";
    case PK_ERROR: return "REACHED ON ERROR";
    case PK_SAC_FLY: return "SACRIFICE FLY";
    case PK_FOUL: return "FOUL BALL";
    case PK_FOUL_OUT: return "FOUL OUT";
    default: return "";
    }
}

static void end_play(void) {
    int batSide = rules_batting(&g.rules), fldSide = rules_fielding(&g.rules);
    int slot = g.rules.batter[batSide];
    BatterStats *bs = &g.rules.bat[batSide][slot];
    PitcherStats *ps = &g.rules.pit[fldSide][g.rules.curPitcher[fldSide]];
    bool count = counts_rules();
    int kind = PK_NONE;
    bool hit = false;
    int hitBases = 0;
    bool ab = true;

    if (g.homeRun) {
        kind = PK_HOMER;
        hit = true;
        hitBases = 4;
        credit_runs_and_bases(slot, true);
    } else if (g.groundRule) {
        kind = PK_GROUND_RULE_DOUBLE;
        hit = true;
        hitBases = 2;
        // award two bases from the time of the pitch
        for (int i = 0; i < MAX_RUNNERS; i++) {
            Runner *r = &g.run[i];
            if (r->state != RS_ACTIVE) continue;
            int b = r->startBase + 2;
            if (b >= 4) {
                r->state = RS_SCORED;
                r->scoreTime = 0;
            } else {
                r->path = (float)b;
                r->target = b;
            }
        }
        credit_runs_and_bases(slot, false);
    } else {
        bool batterOut = g.batterOut;
        bool fly = g.caughtFly;
        int rbi = slot;
        if (fly) {
            bool foulTerritory = !stadium_is_fair(g.interceptPos);
            if (foulTerritory) kind = PK_FOUL_OUT;
            else if (g.launchDeg > 48.0f) kind = PK_POPOUT;
            else if (g.launchDeg < 18.0f) kind = PK_LINEOUT;
            else kind = PK_FLYOUT;
        } else if (batterOut) {
            kind = PK_GROUNDOUT;
        }
        if (g.outsThisPlay >= 3) kind = PK_TRIPLE_PLAY;
        else if (g.outsThisPlay == 2) kind = PK_DOUBLE_PLAY;
        if (!batterOut) {
            int base = g.run[0].state == RS_SCORED ? 4 : g.run[0].lastSafe;
            if (g.errorOnPlay && g.batterBaseAtError == 0) {
                kind = PK_ERROR;
                rbi = -1;
            } else if (g.forceOutOnPlay) {
                kind = PK_FIELDERS_CHOICE;
            } else {
                hit = true;
                hitBases = g.errorOnPlay ? (g.batterBaseAtError < 1 ? 1 : g.batterBaseAtError) : base;
                if (hitBases < 1) hitBases = 1;
                kind = hitBases == 1 ? PK_SINGLE : hitBases == 2 ? PK_DOUBLE : hitBases == 3 ? PK_TRIPLE : PK_INSIDE_PARK_HR;
            }
        }
        if (kind == PK_DOUBLE_PLAY || kind == PK_TRIPLE_PLAY) rbi = -1;
        int outsBefore = g.playOutsBefore;
        credit_runs_and_bases(rbi, false);
        if (fly && g.runsScoredPlay > 0 && outsBefore < 2 && kind != PK_DOUBLE_PLAY && kind != PK_TRIPLE_PLAY) {
            kind = PK_SAC_FLY;
            ab = false;
        }
    }
    g.playKind = kind;
    if (count) {
        if (ab) bs->ab++;
        if (hit) {
            bs->h++;
            ps->h++;
            g.rules.hits[batSide]++;
            if (hitBases == 2) bs->d2++;
            if (hitBases == 3) bs->d3++;
            if (hitBases == 4) {
                bs->hr++;
                ps->hr++;
            }
        }
        if (g.userBatting) {
            if (ab) g.userAB++;
            if (hit) g.userHits++;
            if (hitBases == 4) g.userHR++;
        }
    }
    if (g.userBatting && hitBases == 4 && g.homeRun && g.hrDistance > g.userLongest) g.userLongest = g.hrDistance;
    // practice stats
    PracticeStats *pr = &g.prac;
    pr->lastValid = true;
    pr->lastExit = g.exitMph;
    pr->lastLaunch = g.launchDeg;
    pr->lastDist = g.homeRun ? g.hrDistance : (g.ball.firstLandTime > 0 ? v3len2d(g.ball.firstLand) : v3len2d(g.ball.pos));
    if (g.cfg.mode == MODE_BAT_PRACTICE || g.cfg.mode == MODE_HR_DERBY) {
        pr->contacts++;
        if (hit) pr->hits++;
        if (g.homeRun) pr->homers++;
        if (g.batterOut) pr->outs++;
        if (g.exitMph > pr->bestExit) pr->bestExit = g.exitMph;
        if (g.homeRun && g.hrDistance > pr->longest) pr->longest = g.hrDistance;
    }
    if (g.cfg.mode == MODE_PITCH_PRACTICE && hit) pr->hitsAllowed++;
    if (g.cfg.mode == MODE_HR_DERBY) {
        if (g.homeRun) pr->derbyHR++;
        else if (g.batterOut) pr->derbyOuts++;   // caught, tagged or thrown out
        if (pr->derbyOuts >= g.cfg.derbyOuts) g.modeDone = true;
    }

    char line2[40];
    line2[0] = 0;
    if (g.homeRun) {
        int n = g.runsScoredPlay;
        snprintf(line2, sizeof(line2), "%s  %d FT", n >= 4 ? "GRAND SLAM" : n == 3 ? "3-RUN" : n == 2 ? "2-RUN" : "SOLO",
                 (int)g.hrDistance);
    } else if (g.runsScoredPlay > 0) {
        snprintf(line2, sizeof(line2), "%d RUN%s SCORE%s", g.runsScoredPlay, g.runsScoredPlay > 1 ? "S" : "",
                 g.runsScoredPlay > 1 ? "" : "S");
    } else if (g.cfg.mode == MODE_HR_DERBY) {
        if (g.batterOut) snprintf(line2, sizeof(line2), "OUT %d OF %d", pr->derbyOuts, g.cfg.derbyOuts);
        else snprintf(line2, sizeof(line2), "SAFE - NO OUT");
    } else if (g.cfg.mode != MODE_EXHIBITION) {
        snprintf(line2, sizeof(line2), "EV %d MPH  LA %d", (int)g.exitMph, (int)g.launchDeg);
    }
    game_set_banner(kind_text(kind), line2, g.homeRun ? 2.8f : 1.8f);
    if (g.homeRun) g.hrCelebrate = 2.8f;
    enter_phase(PH_RESULT);
}

static void foul_ball(void) {
    g.foulBall = true;
    g.ballState = BS_DEAD;
    if (counts_rules()) rules_pitch(&g.rules, CALL_FOUL);
    if (g.cfg.mode == MODE_PITCH_PRACTICE) g.prac.strikes++;
    g.playKind = PK_FOUL;
    game_set_banner("FOUL BALL", "", 1.2f);
    enter_phase(PH_RESULT);
}

// ---------------------------------------------------------------- phase updates
static void update_prepitch(float dt) {
    if (g.userPitching) {
        if (btn_pressed(BTN_1)) g.selPitch = PITCH_FB;
        if (btn_pressed(BTN_2)) g.selPitch = PITCH_CB;
        if (btn_pressed(BTN_3)) g.selPitch = PITCH_CH;
        float sp = 2.6f * dt;
        if (btn_down(BTN_LEFT)) g.aim.x += sp;    // pitcher's view looks toward -z: screen-left is +x
        if (btn_down(BTN_RIGHT)) g.aim.x -= sp;
        if (btn_down(BTN_UP)) g.aim.y += sp;
        if (btn_down(BTN_DOWN)) g.aim.y -= sp;
        g.aim.x = fclamp(g.aim.x, -1.8f, 1.8f);
        g.aim.y = fclamp(g.aim.y, 0.7f, 4.4f);
        if (btn_pressed(BTN_A) && g.phaseTime > 0.25f) {
            anim_restart(&g.f[POS_P].ent.anim, ANIM_PITCH, 0.1f);
            enter_phase(PH_WINDUP);
        }
    } else if (g.phaseTime >= g.cpuPitchDelay) {
        anim_restart(&g.f[POS_P].ent.anim, ANIM_PITCH, 0.1f);
        enter_phase(PH_WINDUP);
    }
}

static void update_pci(float dt) {
    if (!g.userBatting || g.cfg.batMode != BATMODE_ZONE) return;
    float sp = 3.2f * dt;
    if (btn_down(BTN_LEFT)) g.pciX -= sp;
    if (btn_down(BTN_RIGHT)) g.pciX += sp;
    if (btn_down(BTN_UP)) g.pciY += sp;
    if (btn_down(BTN_DOWN)) g.pciY -= sp;
    g.pciX = fclamp(g.pciX, -1.5f, 1.5f);
    g.pciY = fclamp(g.pciY, 1.0f, 4.1f);
}

static void update_windup(float dt) {
    (void)dt;
    float rel = anim_event_time(ANIM_PITCH);
    if (g.userPitching && !g.meterStopped) {
        const DiffParams *dp = diff_params(g.cfg.difficulty);
        g.meterPos = g.phaseTime / 0.80f * dp->meterSpeed;
        if (btn_pressed(BTN_A) && g.meterPos > 0.05f) {
            g.meterStopped = true;
            float e = g.meterPos - 0.88f;
            if (e < 0) e = -e;
            g.pitch.meterErr = e / 0.12f;
            set_feedback(g.pitch.meterErr < 0.5f ? "PERFECT RELEASE" : (g.meterPos < 0.88f ? "EARLY RELEASE" : "LATE RELEASE"));
        }
        if (g.meterPos >= 1.0f) {
            g.meterPos = 1.0f;
            g.meterStopped = true;
            g.pitch.meterErr = 2.0f;
            set_feedback("WILD!");
        }
    }
    if (g.phaseTime >= rel) release_pitch();
    else if (g.f[POS_P].ent.handR.y > 0.5f) g.ball.pos = g.f[POS_P].ent.handR;
}

static void start_swing(float t, bool user) {
    g.swing.started = true;
    g.swing.start = t;
    if (user) {
        g.swing.power = btn_down(BTN_CTRL);
        g.swing.aim = btn_down(BTN_UP) ? 1 : (btn_down(BTN_DOWN) ? -1 : 0);
        if (g.cfg.batMode == BATMODE_ZONE) g.swing.aim = 0;
        // sub-frame accuracy: account for when the key actually went down
        uint32_t now = plat_ticks(), pt = btn_press_tick(BTN_A);
        float late = (float)(uint32_t)(now - pt) / (float)PLAT_TICK_HZ;
        if (late > 0.0f && late < 0.05f) g.swing.start = t - late;
    }
    anim_restart(&g.batter.anim, ANIM_BAT_SWING, 0.04f);
}

static void update_pitch(float dt) {
    (void)dt;
    float t = g.phaseTime;
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    float ts = g.userBatting ? dp->pitchTimeScale : 1.0f;
    // batter
    if (!g.swing.started) {
        if (g.userBatting) {
            if (btn_pressed(BTN_A)) start_swing(t, true);
        } else if (g.cpuWillSwing && t >= g.cpuSwingTime) {
            start_swing(g.cpuSwingTime, false);
        } else if (!g.cpuWillSwing && !g.swing.checked && t >= g.pitch.contactTime - 0.16f) {
            Vec3f p = g.pitch.plate;
            if (p.x > -1.2f && p.x < 1.2f && p.y > 1.1f && p.y < 4.0f && rng_float(&g.rng) < 0.3f)
                anim_restart(&g.batter.anim, ANIM_BAT_CHECK, 0.05f);
            g.swing.checked = true;
        }
    }
    if (g.swing.started && !g.swing.resolved && t >= g.swing.start + 0.20f) {
        swing_resolve(&g.swing, &g.pitch, game_current_batter(), g.batterLefty, g.userBatting, g.cfg.batMode, g.pciX,
                      g.pciY, dp, &g.rng, ts);
        if (g.userBatting) set_feedback(swing_timing_text(g.swing.timingErr, dp->userPerfect));
        if (g.cfg.mode == MODE_BAT_PRACTICE || g.cfg.mode == MODE_HR_DERBY) g.prac.swings++;
        if (g.swing.contact) {
            float tc = g.swing.start + 0.20f;
            if (tc > g.pitch.catchTime) tc = g.pitch.catchTime;
            Vec3f at = pitch_pos_at(&g.pitch, tc);
            if (at.z < 0.6f) at.z = 0.6f;
            start_live(at, swing_launch_velocity(&g.swing));
            return;
        }
    }
    // ball flight (exact)
    g.ball.pos = pitch_pos_at(&g.pitch, t < g.pitch.catchTime ? t : g.pitch.catchTime);
    if (t >= g.pitch.catchTime) {
        // in the catcher's mitt
        bool swung = g.swing.started;
        int call;
        if (swung) call = CALL_STRIKE_SWINGING;
        else call = g.pitch.strike ? CALL_STRIKE_LOOKING : CALL_BALL;
        g.lastPitchSwing = swung;
        int res = PR_CONTINUE;
        if (counts_rules()) res = rules_pitch(&g.rules, (CallType)call);
        PracticeStats *pr = &g.prac;
        pr->pitches++;
        if (g.cfg.mode == MODE_PITCH_PRACTICE) {
            if (call == CALL_BALL) pr->balls++;
            else pr->strikes++;
            if (res == PR_STRIKEOUT) pr->ks++;
            if (res == PR_WALK) pr->walks++;
        }
        if (res == PR_STRIKEOUT) {
            g.callResult = PK_STRIKEOUT;
            game_set_banner(swung ? "STRIKEOUT!" : "CALLED STRIKE 3!", "", 1.6f);
            if (g.userPitching) g.userK++;
        } else if (res == PR_WALK) {
            g.callResult = PK_WALK;
            game_set_banner("BALL FOUR", "TAKE YOUR BASE", 1.6f);
        } else if (call == CALL_BALL) {
            g.callResult = PK_BALL;
            game_set_banner("BALL", "", 0.8f);
        } else {
            g.callResult = PK_STRIKE;
            game_set_banner(swung ? "SWINGING STRIKE" : "STRIKE", "", 0.8f);
        }
        if (call != CALL_BALL) anim_restart(&g.umpire.anim, ANIM_UMP_STRIKE, 0.1f);
        g.ballState = BS_HELD;
        g.holder = POS_C;
        enter_phase(PH_PITCH_END);
    }
}

static void update_pitch_end(float dt) {
    (void)dt;
    g.ball.pos = g.f[POS_C].ent.handL.y > 0.3f ? g.f[POS_C].ent.handL : v3(0, 2.5f, CATCHER_Z);
    float wait = (g.callResult == PK_STRIKEOUT || g.callResult == PK_WALK) ? 1.5f : 0.9f;
    if (cpu_only()) wait *= 0.6f;
    if (g.phaseTime < wait && !(g.phaseTime > 0.3f && btn_pressed(BTN_A) && g.userBatting == false && g.userPitching == false))
        return;
    if (g.callResult == PK_STRIKEOUT || g.callResult == PK_WALK) {
        if (g.callResult == PK_WALK && g.cfg.mode != MODE_EXHIBITION && g.cfg.mode != MODE_PITCH_PRACTICE) {
            g.rules.bases[0] = g.rules.bases[1] = g.rules.bases[2] = -1;
        }
        if (g.cfg.mode != MODE_EXHIBITION && g.cfg.mode != MODE_PITCH_PRACTICE) g.rules.balls = g.rules.strikes = 0;
        after_plate_appearance();
    } else {
        start_prepitch();
    }
}

// Ball thrown/deflected into the stands: two bases from the last base each runner held.
static void dead_ball_award(void) {
    g.ballState = BS_DEAD;
    g.ball.mode = BM_DEAD;
    for (int i = 0; i < MAX_RUNNERS; i++) {
        Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE) continue;
        int nb = r->lastSafe + 2;
        if (nb < r->target) nb = r->target;
        if (nb >= 4) {
            r->state = RS_SCORED;
            r->scoreTime = g.playTime;
            r->ent.visible = false;
        } else {
            r->path = (float)nb;
            r->target = nb;
            r->lastSafe = nb;
            if (i == 0) r->reachedFirst = true;
        }
    }
    game_set_banner("OUT OF PLAY", "TWO BASES", 1.2f);
    end_play();
}

static void update_live(float dt) {
    g.playTime += dt;
    // ball physics
    if (g.ballState == BS_BATTED || g.ballState == BS_THROWN || g.ballState == BS_LOOSE) {
        bool wasAir = g.airborneSinceContact;
        int bouncesBefore = g.ball.bounces;
        bool fenceBefore = g.ball.hitFence;
        ball_step(&g.ball, dt);
        if (g.ballState == BS_BATTED && (g.ball.landed || g.ball.onGround || g.ball.bounces > 0)) {
            g.airborneSinceContact = false;
            if (wasAir) {
                runners_on_landing();
                g.predTimer = 0.0f;
            }
        }
        if (g.ball.bounces != bouncesBefore || g.ball.hitFence != fenceBefore) g.predTimer = 0.0f;
    }
    // out of play (into the stands / dugout over a foul-territory wall)
    if (g.ball.outOfPlay && g.ballState != BS_DEAD && !g.homeRun && !g.groundRule) {
        if (g.ballState == BS_BATTED && !g.fairDecided) {
            g.fairDecided = true;
            g.fair = false;
        } else if (g.ballState == BS_BATTED && g.fair) {
            g.groundRule = true;
        } else if (g.ballState == BS_LOOSE || g.ballState == BS_THROWN) {
            dead_ball_award();
            return;
        }
    }
    // over the outfield fence: home run, ground-rule double or foul
    if ((g.ballState == BS_BATTED || g.ballState == BS_LOOSE) && g.ball.overFence && !g.homeRun && !g.groundRule) {
        float phi = g.ball.overFencePhi;
        bool fairPhi = phi >= -45.0f * DEG2RAD && phi <= 45.0f * DEG2RAD;
        if (g.ballState == BS_BATTED && g.airborneSinceContact && fairPhi) {
            g.homeRun = true;
            g.fairDecided = true;
            g.fair = true;
        } else if (g.ballState == BS_BATTED && !g.fairDecided && !fairPhi) {
            g.fairDecided = true;
            g.fair = false;
        } else {
            g.groundRule = true;   // bounced over (or deflected over) after being fair
            g.fairDecided = true;
            g.fair = true;
        }
    }
    // fair / foul
    if (g.ballState == BS_BATTED && !g.fairDecided) {
        Vec3f b = g.ball.pos;
        if (g.ball.landed && v3len2d(g.ball.firstLand) >= 90.0f) {
            g.fairDecided = true;
            g.fair = stadium_is_fair(g.ball.firstLand);
        } else if (!g.airborneSinceContact && v3len2d(b) >= 90.0f) {
            g.fairDecided = true;
            g.fair = stadium_is_fair(b);
        } else if (!g.airborneSinceContact && g.ball.onGround && ball_speed(&g.ball) < 1.0f) {
            g.fairDecided = true;
            g.fair = stadium_is_fair(b);
        } else if (!stadium_in_play_area(b) && b.y < 12.0f) {
            g.fairDecided = true;
            g.fair = false;
        }
    }
    if (g.fairDecided && !g.fair && !g.caughtFly) {
        foul_ball();
        return;
    }
    if (g.homeRun || g.groundRule) {
        g.ballState = g.homeRun ? BS_LOOSE : BS_DEAD;   // keep a HR flying into the seats
        g.playEndTimer += dt;
        if (g.playEndTimer == dt) {
            game_set_banner(g.homeRun ? "HOME RUN!" : "GROUND-RULE DOUBLE", "", 2.0f);
        }
        fielding_update_entities(dt);
        if (g.playEndTimer > (g.homeRun ? 2.2f : 1.2f)) end_play();
        return;
    }
    // Every mode (derby and batting practice included) plays the ball out: the
    // fielders field it and throw, the batter runs, and the only outs are a
    // fly caught before it lands, a tag, or the ball beating a forced runner
    // to the base (fielding.cpp check_outs / catch_ball).
    fielding_update(dt);
    runners_update(dt);
    fielding_update_entities(dt);
    // user baserunning
    if (g.userBatting) {
        if (btn_pressed(BTN_UP)) runners_user_advance(1);
        if (btn_pressed(BTN_DOWN)) runners_user_advance(-1);
    }
    // end conditions
    bool threeOuts = g.rules.outs >= 3 && counts_rules();
    bool settled = g.ballState == BS_HELD && runners_all_stopped();
    bool batterDone = g.run[0].state != RS_ACTIVE || g.run[0].reachedFirst;
    if (threeOuts || (settled && batterDone)) {
        g.playEndTimer += dt;
        if (g.playEndTimer > (threeOuts ? 0.8f : 0.5f)) end_play();
    } else {
        g.playEndTimer = 0.0f;
    }
    if (g.phase == PH_LIVE && g.playTime > 25.0f) end_play();
}

static void update_result(float dt) {
    (void)dt;
    if (g.homeRun && g.ballState == BS_LOOSE) ball_step(&g.ball, dt);
    for (int i = 0; i < MAX_RUNNERS; i++)
        if (g.run[i].state == RS_ACTIVE) player_update(&g.run[i].ent, dt);
    fielding_update_entities(dt);
    float wait = g.foulBall ? 1.0f : (g.homeRun ? 2.4f : 1.6f);
    if (cpu_only()) wait *= 0.7f;
    bool skip = g.phaseTime > 0.4f && btn_pressed(BTN_A);
    if (g.phaseTime < wait && !skip) return;
    if (g.modeDone) {
        enter_phase(PH_GAME_OVER);
        return;
    }
    if (g.foulBall) {
        start_prepitch();
        return;
    }
    after_plate_appearance();
}

static void update_inning_end(float dt) {
    (void)dt;
    bool skip = g.phaseTime > 0.5f && btn_pressed(BTN_A);
    float wait = cpu_only() ? 2.0f : 3.5f;
    if (g.phaseTime < wait && !skip) return;
    rules_next_half(&g.rules);
    if (g.rules.gameOver) {
        enter_phase(PH_GAME_OVER);
        return;
    }
    ai_manage_pitcher(rules_fielding(&g.rules));
    start_prepitch();
}

// ---------------------------------------------------------------- cameras
// Ball-in-play camera. It keeps the ball, every runner (the batter-runner
// included) and, while a throw is in the air, the base it is going to inside
// the picture, so the runners and any play at a base can be seen. The camera
// sits behind the middle of those points looking down about 30 degrees; its
// distance is adjusted a little every step until all of them project inside
// the screen, clear of the scorebug and the name bar.
static Vec3f s_camPts[2 * MAX_RUNNERS + 2];
static int s_camN;

static void cam_place(float d, float cx, float cz, float h, Vec3f *pos, Vec3f *tgt) {
    *pos = v3(cx * 0.6f, 12.0f + d * 0.5f, cz - d * 0.866f);
    *tgt = v3(cx, h * 0.45f, cz);
}

static bool cam_fits(float d, float cx, float cz, float h) {
    Vec3f pos, tgt;
    cam_place(d, cx, cz, h, &pos, &tgt);
    Vec3f f = v3sub(tgt, pos);
    f = v3scale(f, 1.0f / v3len(f));
    Vec3f r = v3(f.z, 0.0f, -f.x);   // horizontal, perpendicular to f
    r = v3scale(r, 1.0f / v3len(r));
    Vec3f u = v3(r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x);
    for (int i = 0; i < s_camN; i++) {
        Vec3f v = v3sub(s_camPts[i], pos);
        float z = v3dot(v, f);
        if (z < 5.0f) return false;
        float x = v3dot(v, r), y = v3dot(v, u);
        // tan(28 deg) = 0.53 across; up/down 0.40 on the 4:3 screen, of which
        // about 75 % is clear of the HUD bars
        if (x > 0.46f * z || x < -0.46f * z) return false;
        if (y > 0.28f * z || y < -0.28f * z) return false;
    }
    return true;
}

void game_play_camera(Vec3f *pos, Vec3f *tgt, float *fov) {
    Vec3f b = g.ball.pos;
    if (g.ballState == BS_DEAD && !g.homeRun) b = g.landingMark;
    s_camN = 0;
    s_camPts[s_camN++] = b;
    if (!g.homeRun) {   // a home run trot needs no framing: follow the ball
        for (int i = 0; i < MAX_RUNNERS; i++) {
            const Runner *r = &g.run[i];
            if (r->state != RS_ACTIVE) continue;
            s_camPts[s_camN++] = r->ent.pos;
            s_camPts[s_camN++] = v3add(r->ent.pos, v3(0, 6.5f, 0));
        }
        if (g.ballState == BS_THROWN && g.throwBase >= 0) s_camPts[s_camN++] = kBasePos[g.throwBase & 3];
    }
    float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
    for (int i = 0; i < s_camN; i++) {
        if (s_camPts[i].x < minX) minX = s_camPts[i].x;
        if (s_camPts[i].x > maxX) maxX = s_camPts[i].x;
        if (s_camPts[i].z < minZ) minZ = s_camPts[i].z;
        if (s_camPts[i].z > maxZ) maxZ = s_camPts[i].z;
    }
    const float cx = (minX + maxX) * 0.5f, cz = (minZ + maxZ) * 0.5f;
    const float h = b.y > 0.0f ? b.y : 0.0f;
    float d = g.playCamD < 60.0f ? 60.0f : g.playCamD;
    // grow quickly when something is leaving the picture, shrink slowly
    for (int k = 0; k < 4 && d < 700.0f && !cam_fits(d, cx, cz, h); k++) d *= 1.1f;
    if (d > 60.0f && cam_fits(d / 1.03f, cx, cz, h)) d /= 1.03f;
    g.playCamD = d;
    cam_place(d, cx, cz, h, pos, tgt);
    *fov = 56;
}

static void update_camera(float dt) {
    if (btn_pressed(BTN_TAB)) g.camMode = (g.camMode + 1) % CAM_MODES;
    int mode = g.camMode;
    bool playView = g.phase == PH_LIVE || (g.phase == PH_RESULT && !g.foulBall);
    Vec3f pos, tgt;
    float fov;
    float stiff = 5.0f;
    if (g.phase == PH_INNING_END || g.phase == PH_GAME_OVER) {
        float a = g.phaseTime * 0.12f;
        pos = v3(fsin(a) * 230.0f, 95.0f, 160.0f - fcos(a) * 230.0f);
        tgt = v3(0, 0, 150);
        fov = 62;
        stiff = 2.0f;
    } else if (mode == CAM_OVERVIEW) {
        pos = v3(0, 190, -110);
        tgt = v3(0, 0, 190);
        fov = 62;
    } else if (playView) {
        game_play_camera(&pos, &tgt, &fov);
        stiff = 3.5f;
    } else {
        bool pitchCam = mode == CAM_PITCHER || (mode == CAM_AUTO && g.userPitching && !g.userBatting);
        if (pitchCam && g.phase == PH_PREPITCH) {
            // aiming: tight shot of the zone from behind the mound
            pos = v3(1.5f, 12.0f, 84.0f);
            tgt = v3(0, 2.6f, 0);
            fov = 12;
        } else if (pitchCam) {
            // delivery: pull in over the pitcher's shoulder so the windup and
            // the ball's whole flight are on screen
            pos = v3(2.8f, 10.0f, 80.0f);
            tgt = v3(0, 2.6f, 0);
            fov = 30;
        } else {
            pos = v3(0, 7.5f, -16.0f);
            tgt = v3(0, -0.5f, 40.0f);
            fov = 48;
        }
        stiff = 4.0f;
    }
    camera_set(&g.cam, pos, tgt, fov);
    camera_update(&g.cam, dt, stiff);
}

// ---------------------------------------------------------------- main step
void game_step(float dt) {
    if (g.paused) return;
    g.phaseTime += dt;
    if (g.bannerTime > 0) g.bannerTime -= dt;
    for (int i = 0; i < 4; i++)
        if (g.calls[i].time > 0) g.calls[i].time -= dt;
    if (g.feedbackTime > 0) g.feedbackTime -= dt;
    if (g.hrCelebrate > 0) g.hrCelebrate -= dt;
    switch (g.phase) {
    case PH_PREPITCH:
        update_prepitch(dt);
        update_pci(dt);
        break;
    case PH_WINDUP:
        update_windup(dt);
        update_pci(dt);
        break;
    case PH_PITCH:
        update_pitch(dt);
        update_pci(dt);
        break;
    case PH_PITCH_END: update_pitch_end(dt); break;
    case PH_LIVE: update_live(dt); break;
    case PH_RESULT: update_result(dt); break;
    case PH_INNING_END: update_inning_end(dt); break;
    default: break;
    }
    // entity animation outside live play
    if (g.phase == PH_PREPITCH || g.phase == PH_WINDUP || g.phase == PH_PITCH || g.phase == PH_PITCH_END) {
        fielding_update_entities(dt);
        for (int i = 1; i < MAX_RUNNERS; i++)
            if (g.run[i].state == RS_ACTIVE) player_update(&g.run[i].ent, dt);
        if (g.batter.visible) {
            if (anim_finished(&g.batter.anim) && g.batter.anim.clip != ANIM_BAT_STANCE)
                anim_play(&g.batter.anim, ANIM_BAT_STANCE, 0.3f);
            player_update(&g.batter, dt);
        }
        // pitcher returns to idle after the follow-through
        PlayerEntity *pe = &g.f[POS_P].ent;
        if (pe->anim.clip == ANIM_PITCH && anim_finished(&pe->anim)) anim_play(&pe->anim, ANIM_READY, 0.3f);
    }
    player_update(&g.umpire, dt);
    if (g.umpire.anim.clip == ANIM_UMP_STRIKE && anim_finished(&g.umpire.anim)) anim_play(&g.umpire.anim, ANIM_UMPIRE, 0.3f);
    // motion trail behind a ball in flight (pitched, batted or thrown)
    bool moving = (g.ballState == BS_PITCH || g.ballState == BS_BATTED || g.ballState == BS_THROWN) &&
                  (g.ball.mode == BM_PITCH || g.ball.mode == BM_FREE) && !g.ball.onGround;
    baseball_trail_update(g.ball.pos, moving);
    update_camera(dt);
}
