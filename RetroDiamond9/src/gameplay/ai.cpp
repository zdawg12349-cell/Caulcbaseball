// RETRO DIAMOND 9 - ai.cpp
// CPU decision making: pitch selection, batter swing decisions, throw
// selection, baserunning aggressiveness and bullpen management. Difficulty
// changes these mechanics (reaction, perception noise, control, timing,
// error rates), never the dice of the outcome itself.
#include "game_state.h"
#include "../entities/stadium.h"

static const DiffParams kDiff[DIFF_COUNT] = {
    // react speed err  tSig  eye   chase ctrl  paint win    perf   pci   meter tscale margin tdelay mistake
    {0.42f, 0.92f, 1.8f, 1.40f, 0.50f, 1.35f, 1.45f, 0.25f, 0.115f, 0.022f, 1.25f, 0.80f, 0.80f, 0.60f, 0.35f, 0.25f},
    {0.28f, 1.00f, 1.0f, 1.00f, 0.32f, 1.00f, 1.00f, 0.50f, 0.100f, 0.016f, 1.00f, 1.00f, 0.90f, 0.35f, 0.18f, 0.10f},
    {0.17f, 1.05f, 0.5f, 0.78f, 0.20f, 0.72f, 0.78f, 0.75f, 0.085f, 0.012f, 0.85f, 1.22f, 1.00f, 0.25f, 0.06f, 0.02f},
};

const DiffParams *diff_params(int d) {
    if (d < 0 || d >= DIFF_COUNT) d = DIFF_NORMAL;
    return &kDiff[d];
}

// ---------------------------------------------------------------- pitching
void ai_choose_pitch(int *type, Vec3f *target) {
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    const RulesState *s = &g.rules;
    Rng *r = &g.rng;
    // pitch type
    float pFB = 0.55f, pCB = 0.25f;
    if (s->strikes == 2) { pFB = 0.42f; pCB = 0.36f; }
    if (s->balls >= 2 && s->balls > s->strikes) { pFB = 0.72f; pCB = 0.14f; }
    if (g.cfg.mode == MODE_HR_DERBY) { pFB = 1.0f; pCB = 0.0f; }
    float u = rng_float(r);
    *type = u < pFB ? PITCH_FB : (u < pFB + pCB ? PITCH_CB : PITCH_CH);
    // location
    float x, y;
    if (g.cfg.mode == MODE_HR_DERBY) {
        x = rng_signed(r) * 0.25f;
        y = 2.5f + rng_signed(r) * 0.25f;
    } else {
        bool chase = false;
        if (s->balls < 3) chase = rng_float(r) < (s->strikes == 2 ? 0.48f : 0.18f);
        if (chase) {
            int k = (int)rng_range(r, 3);
            if (k == 0) { x = rng_signed(r) * 0.5f; y = 1.05f + rng_float(r) * 0.3f; }
            else { x = (k == 1 ? -1.0f : 1.0f) * (1.0f + rng_float(r) * 0.3f); y = 1.6f + rng_float(r) * 1.6f; }
        } else if (rng_float(r) < dp->cpuPaint) {
            // work the edges (corners and the borders of the zone)
            if (rng_float(r) < 0.5f) {
                x = (rng_float(r) < 0.5f ? -1.0f : 1.0f) * (0.6f + rng_float(r) * 0.3f);
                y = 1.7f + rng_float(r) * 1.7f;
            } else {
                x = rng_signed(r) * 0.8f;
                y = rng_float(r) < 0.65f ? 1.55f + rng_float(r) * 0.3f : 3.25f + rng_float(r) * 0.3f;
            }
        } else {
            x = rng_signed(r) * 0.55f;
            y = 1.9f + rng_float(r) * 1.3f;
        }
        if (*type == PITCH_CB) y -= 0.25f;
    }
    *target = v3(x, y, PLATE_Z);
}

// ---------------------------------------------------------------- batting
void ai_batter_decide(void) {
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    const PlayerData *b = game_current_batter();
    const RulesState *s = &g.rules;
    Rng *r = &g.rng;
    float noise = dp->cpuEyeNoise * (1.3f - b->eye / 99.0f * 0.6f);
    Vec3f seen = g.pitch.plate;
    seen.x += rng_gauss(r) * noise;
    seen.y += rng_gauss(r) * noise;
    bool zone = pitch_in_zone(seen);
    float p;
    if (zone) {
        p = 0.66f;
        if (s->strikes == 2) p = 0.88f;
        if (s->balls == 3 && s->strikes < 2) p = 0.45f;
        if (s->balls == 3 && s->strikes == 0) p = 0.10f;
        if (s->balls == 0 && s->strikes == 0) p = 0.58f;
    } else {
        p = (0.26f + (s->strikes == 2 ? 0.16f : 0.0f)) * dp->cpuChase * (1.25f - b->eye / 99.0f * 0.7f);
        if (s->balls == 3 && s->strikes < 2) p *= 0.4f;
    }
    if (g.cfg.mode == MODE_HR_DERBY) p = zone ? 0.9f : 0.2f;
    g.cpuWillSwing = rng_float(r) < p;
    float sigma = (0.050f - b->contact * 0.00018f) * dp->cpuTimingSigma;
    float bias = 0.0f;
    if (g.pitch.type == PITCH_CH) bias = -0.018f;
    else if (g.pitch.type == PITCH_CB) bias = -0.010f;
    else if (g.pitch.mph > 95.0f) bias = 0.006f;
    if (g.cfg.difficulty == DIFF_HARD) bias *= 0.6f;
    float e = bias + rng_gauss(r) * sigma;
    g.cpuSwingTime = g.pitch.contactTime - 0.20f + e;
    if (g.cpuSwingTime < 0.02f) g.cpuSwingTime = 0.02f;
    g.swing.aim = 0;
    float lift = (b->power - 40) / 100.0f;
    if (s->bases[2] >= 0 && s->outs < 2) lift += 0.25f;
    if (rng_float(r) < lift) g.swing.aim = 1;
    g.swing.power = b->power > 72 && s->balls > s->strikes && rng_float(r) < 0.35f;
}

// ---------------------------------------------------------------- throwing
// Returns 0..3 = throw to base (0 = home), 10+b = run to base b, 20+i = chase runner i, -1 = hold.
int ai_choose_throw(int fi, float *marginOut) {
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    const Fielder *f = &g.f[fi];
    bool cpu = !g.cfg.user[rules_fielding(&g.rules)];
    float bestScore = -1e9f, secondScore = -1e9f;
    int best = -1, second = -1;
    float bestMargin = -1e9f;
    for (int i = 0; i < MAX_RUNNERS; i++) {
        const Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE) continue;
        int b;
        bool force;
        if (r->mustRetouch) {
            b = r->startBase;
            force = true;
        } else {
            if (r->target <= r->path && r->delay <= 0.0f) continue;   // safe and stopped (or retreating safely)
            b = r->target;
            force = r->forced && b == r->startBase + 1;
        }
        float tr = r->mustRetouch ? runner_time_to(r, r->startBase) : runner_time_to(r, b);
        Vec3f bp = kBasePos[b & 3];
        float d = v3dist2d(f->ent.pos, bp);
        int rcv = fielding_cover_fielder(b & 3);
        float tSelf = d / (f->topSpeed * 0.9f) + 0.15f;
        float tThrow = fielding_throw_time(f, d) + 0.05f;
        if (rcv != fi) {
            // the receiver has to be on the bag to take the throw
            const Fielder *rf = &g.f[rcv];
            float tRcv = v3dist2d(rf->ent.pos, bp) / rf->topSpeed + (rf->react > 0 ? rf->react : 0.0f);
            if (tRcv > tThrow) tThrow = tRcv + 0.1f;
        }
        bool self = rcv == fi ? d < 60.0f : (d < 30.0f && tSelf < tThrow);
        float tt = self ? tSelf : tThrow;
        tt += force ? 0.05f : 0.30f;
        float margin = tr - tt;
        float score = margin + 0.12f * b;
        int code = self ? 10 + (b & 3) : (b & 3);
        if (score > bestScore) {
            secondScore = bestScore;
            second = best;
            bestScore = score;
            best = code;
            bestMargin = margin;
        } else if (score > secondScore) {
            secondScore = score;
            second = code;
        }
    }
    *marginOut = bestMargin;
    if (best >= 0 && bestMargin > -0.08f) {
        if (cpu && second >= 0 && rng_float(&g.rng) < dp->throwMistake) return second;
        return best;
    }
    // no out available: chase a nearby runner caught off base
    for (int i = 0; i < MAX_RUNNERS; i++) {
        const Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE || r->path == (float)(int)r->path) continue;
        if (v3dist2d(runner_path_pos(r->path), f->ent.pos) < 14.0f) return 20 + i;
    }
    // runners still moving: throw ahead of the lead runner to hold them
    int lead = -1;
    float leadPath = -1.0f;
    for (int i = 0; i < MAX_RUNNERS; i++) {
        const Runner *r = &g.run[i];
        if (r->state == RS_ACTIVE && r->path > leadPath && r->target > r->path) {
            leadPath = r->path;
            lead = i;
        }
    }
    if (lead >= 0) {
        int b = g.run[lead].target & 3;
        int rcv = fielding_cover_fielder(b);
        if (rcv != fi && v3dist2d(g.f[rcv].ent.pos, kBasePos[b]) < 30.0f) return b;
    }
    // ball in the outfield: get it back to the infield
    if (v3len2d(f->ent.pos) > 150.0f) return 2;
    return -1;
}

// ---------------------------------------------------------------- baserunning
bool ai_runner_should_advance(const Runner *r) {
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    int here = (int)(r->path + 0.001f);
    int next = here + 1;
    if (next > 4) return false;
    if (g.ballState == BS_BATTED && g.airborneSinceContact && g.interceptAir && !g.caughtFly) return false;
    if (g.ballState == BS_DEAD) return false;
    Vec3f nb = kBasePos[next & 3];
    float tRun = BASE_DIST / r->speed + 0.2f;
    float tDef;
    if (g.holder >= 0) {
        const Fielder *f = &g.f[g.holder];
        float d = v3dist2d(f->ent.pos, nb);
        tDef = fielding_throw_time(f, d) + 0.1f;
        if (f->action > 0) tDef += f->action;
        if (f->throwBase >= 0) tDef = f->throwRelease + d / fielding_throw_speed_for(f, d);
    } else if (g.ballState == BS_THROWN && g.throwTo >= 0) {
        const Fielder *rc = &g.f[g.throwTo];
        float sp = v3len2d(g.ball.vel);
        if (sp < 30.0f) sp = 30.0f;
        float fl = v3dist2d(g.ball.pos, rc->ent.pos) / sp;
        tDef = (g.throwBase == (next & 3)) ? fl : fl + 0.3f + fielding_throw_time(rc, v3dist2d(rc->ent.pos, nb));
    } else {
        int c = g.chaser >= 0 ? g.chaser : 0;
        const Fielder *f = &g.f[c];
        float tGet = g.interceptTime - g.playTime;
        if (tGet < 0) tGet = v3dist2d(f->ent.pos, fielding_ball_ground()) / f->topSpeed;
        tGet += 0.25f;
        tDef = tGet + fielding_throw_time(f, v3dist2d(g.interceptPos, nb));
    }
    bool cpuRunner = !g.cfg.user[rules_batting(&g.rules)];
    float margin = cpuRunner ? dp->runMargin : 0.35f;
    // per-runner, per-base judgement noise (deterministic so re-evaluation doesn't add tries)
    if (cpuRunner) margin += ((float)((r->slot * 7 + next * 13 + g.rules.inning * 5) % 31) / 31.0f - 0.5f) * 0.3f;
    if (next == 4 && g.rules.outs == 2) margin -= 0.15f;   // two outs: be aggressive scoring
    return tDef - tRun > margin;
}

// ---------------------------------------------------------------- bullpen
void ai_manage_pitcher(int side) {
    if (g.cfg.user[side] && g.cfg.mode == MODE_EXHIBITION) return;
    if (g.cfg.mode != MODE_EXHIBITION) return;
    int cur = g.rules.curPitcher[side];
    if (cur >= 2) return;
    const PlayerData *pd = &team_get(g.cfg.team[side])->pitchers[cur];
    float fat = pitch_fatigue(pd, g.rules.pit[side][cur].pitches);
    bool shelled = g.rules.runsThisHalf >= 4 && fat > 0.3f;
    if (fat >= 1.0f || shelled) game_change_pitcher(side, cur + 1);
}
