// RETRO DIAMOND 9 - fielding.cpp
// Defensive positioning, interception planning from the ball prediction,
// base coverage, catching (with rating/difficulty-based errors), throwing,
// force outs, tag outs and retouch appeals. The user's fielder shares all of
// this and only overrides movement/throw decisions.
#include "fielding.h"
#include "../entities/stadium.h"
#include "../platform/input.h"

static const Vec3f kHomeSpots[NUM_FIELDERS] = {
    {0.0f, 0.0f, 60.5f},     // P
    {0.0f, 0.0f, -3.0f},     // C
    {56.0f, 0.0f, 80.0f},    // 1B
    {30.0f, 0.0f, 138.0f},   // 2B
    {-56.0f, 0.0f, 80.0f},   // 3B
    {-30.0f, 0.0f, 138.0f},  // SS
    {-148.0f, 0.0f, 252.0f}, // LF
    {0.0f, 0.0f, 305.0f},    // CF
    {148.0f, 0.0f, 252.0f},  // RF
};

static int s_cover[4] = {POS_C, POS_1B, POS_SS, POS_3B};

static inline bool cpu_fielding(void) { return !g.cfg.user[rules_fielding(&g.rules)]; }

float fielding_throw_speed(const Fielder *f) { return mph_to_fps(68.0f + f->pd->arm * 0.27f); }

float fielding_throw_speed_for(const Fielder *f, float dist) {
    float k = 1.0f - (dist - 150.0f) / 600.0f;
    return fielding_throw_speed(f) * fclamp(k, 0.8f, 1.0f);
}

float fielding_release_time(const Fielder *f, float dist) {
    float t = 0.32f * (1.15f - f->pd->arm * 0.003f);
    if (dist > 150.0f) t += fminf_((dist - 150.0f) / 300.0f, 0.6f);
    return t;
}

float fielding_throw_time(const Fielder *f, float dist) {
    float v = fielding_throw_speed_for(f, dist);
    // flight on a flat arc: horizontal speed drops on long throws (needs loft)
    float s2 = dist * GRAVITY / (v * v);
    float c = s2 < 1.0f ? 1.0f - 0.25f * s2 : 0.75f;
    return fielding_release_time(f, dist) + dist / (v * c);
}

static Vec3f base_pos(int b) { return kBasePos[b & 3]; }

Vec3f fielding_ball_ground(void) { return v3(g.ball.pos.x, 0.0f, g.ball.pos.z); }

static float face_toward(Vec3f from, Vec3f to) { return fatan2(to.x - from.x, to.z - from.z); }

void fielding_reset_positions(void) {
    int ft = game_fielding_team();
    int side = rules_fielding(&g.rules);
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    for (int i = 0; i < NUM_FIELDERS; i++) {
        Fielder *f = &g.f[i];
        f->pd = team_fielder(ft, i + 1, g.rules.curPitcher[side]);
        Uniform u = team_uniform(ft, side == TEAM_HOME, f->pd->skin);
        Vec3f hp = kHomeSpots[i];
        if (i == POS_P) hp.y = MOUND_HEIGHT;
        uint8_t gear = GEAR_CAP | GEAR_GLOVE;
        int clip = ANIM_READY;
        float heading = face_toward(hp, v3(0, 0, 0));
        if (i == POS_C) {
            gear = GEAR_CATCHER | GEAR_GLOVE;
            clip = ANIM_CATCHER;
            heading = 0.0f;
        } else if (i == POS_P) {
            clip = ANIM_IDLE;
            heading = PI_F;
        }
        player_init(&f->ent, hp, heading, &u, gear, f->pd->throws == 1, clip);
        f->home = hp;
        f->target = hp;
        f->vel = v3(0, 0, 0);
        f->task = FT_IDLE;
        f->coverBase = -1;
        float spd = 23.0f + f->pd->speed * 0.07f + (i >= POS_LF ? 1.0f : 0.0f);
        if (i == POS_P || i == POS_C) spd = 22.0f + f->pd->speed * 0.05f;
        if (cpu_fielding()) spd *= dp->fielderSpeed;
        f->topSpeed = spd;
        f->react = 0.0f;
        f->action = 0.0f;
        f->hasBall = false;
        f->holdTime = 0.0f;
        f->throwBase = -1;
        f->throwRelease = 0.0f;
        f->userControlled = false;
    }
    g.holder = -1;
    g.throwTo = -1;
    g.chaser = -1;
    g.userFielder = -1;
}

int fielding_cover_fielder(int base) { return s_cover[base & 3]; }

// ---------------------------------------------------------------- interception
// Earliest time (from now) fielder i can reach the predicted ball path.
static float intercept_for(int i, Vec3f *where, bool *air) {
    const Fielder *f = &g.f[i];
    const BallPrediction *p = &g.pred;
    float lag = (f->react > 0 ? f->react : 0.0f) + (f->action > 0 ? f->action : 0.0f) + 0.40f;
    float reach = (i == POS_C || i == POS_P) ? 2.6f : 3.4f;
    for (int k = 0; k < p->n; k++) {
        Vec3f b = p->p[k];
        if (b.y > 7.4f) continue;
        if (!stadium_in_play_area(b)) continue;
        float t = k * p->dt;
        float run = f->topSpeed * (t - lag);
        if (run < 0) run = 0;
        run += reach;
        float dx = b.x - f->ent.pos.x, dz = b.z - f->ent.pos.z;
        if (dx * dx + dz * dz <= run * run) {
            *where = v3(b.x, 0, b.z);
            *air = !p->ground[k] && (p->landTime < 0 || t < p->landTime);
            return t;
        }
    }
    // ball comes to rest (or prediction horizon reached): run to the final point
    Vec3f e = p->n > 0 ? p->p[p->n - 1] : g.ball.pos;
    e.y = 0;
    if (!stadium_in_play_area(e)) {
        // into the stands: chase to the wall for show
        float phi = stadium_spray_angle(e);
        float r = stadium_fence_dist(phi) - 4.0f;
        if (!stadium_is_fair(e)) r = v3len2d(e) * 0.8f;
        e = v3(r * fsin(phi), 0, r * fcos(phi));
    }
    *where = e;
    *air = false;
    float d = v3dist2d(f->ent.pos, e);
    float tEnd = p->n > 0 ? (p->n - 1) * p->dt : 0.0f;
    return fmaxf_(tEnd, lag + d / f->topSpeed);
}

static void predict_now(void) {
    ball_predict(&g.ball, &g.pred, 10.0f);
    g.predTimer = 0.25f;
    g.predAge = 0.0f;
}

void fielding_assign(void) {
    predict_now();
    int best = -1;
    float bestT = 1e9f;
    Vec3f bestPos = g.ball.pos;
    bool bestAir = false;
    for (int i = 0; i < NUM_FIELDERS; i++) {
        Fielder *f = &g.f[i];
        if (f->hasBall) continue;
        Vec3f w;
        bool air;
        float t = intercept_for(i, &w, &air);
        // pitcher/catcher only take balls near them; prefer infielders on short balls
        if (i == POS_C && v3len2d(w) > 40.0f) t += 3.0f;
        if (i == POS_P && v3len2d(w) > 100.0f) t += 2.0f;
        if (i == g.chaser) t -= 0.35f;   // hysteresis: don't flip chasers on small differences
        if (t < bestT) {
            bestT = t;
            best = i;
            bestPos = w;
            bestAir = air;
        }
    }
    g.chaser = best;
    g.interceptPos = bestPos;
    g.interceptTime = g.playTime + bestT;
    g.interceptAir = bestAir;
    g.landingMark = g.pred.landTime > 0 ? g.pred.landPos : bestPos;
    g.showLanding = g.pred.landTime > 0 && g.airborneSinceContact;

    // base coverage
    bool leftSide = bestPos.x < 0;
    int cov[4];
    cov[0] = (best == POS_C) ? POS_P : POS_C;
    cov[1] = (best == POS_1B) ? (best == POS_P ? POS_2B : POS_P) : POS_1B;
    if (best == POS_1B && cov[1] == POS_P && g.f[POS_P].hasBall) cov[1] = POS_2B;
    cov[2] = leftSide ? POS_2B : POS_SS;
    if (cov[2] == best) cov[2] = (best == POS_2B) ? POS_SS : POS_2B;
    if (cov[2] == cov[1]) cov[2] = POS_SS;
    cov[3] = POS_3B;
    if (best == POS_3B) cov[3] = (cov[2] != POS_SS) ? POS_SS : POS_P;
    if (cov[3] == cov[0] || cov[3] == cov[1]) cov[3] = POS_LF;
    for (int b = 0; b < 4; b++) s_cover[b] = cov[b];

    for (int i = 0; i < NUM_FIELDERS; i++) {
        Fielder *f = &g.f[i];
        if (f->hasBall) continue;
        f->coverBase = -1;
        if (i == best) {
            f->task = FT_CHASE;
            f->target = bestPos;
            continue;
        }
        int cb = -1;
        for (int b = 0; b < 4; b++)
            if (cov[b] == i) cb = b;
        if (cb >= 0) {
            f->task = FT_COVER;
            f->coverBase = cb;
            Vec3f bp = base_pos(cb);
            // stand on the bag, slightly toward the ball side
            Vec3f off = v3sub(bestPos, bp);
            float l = v3len2d(off);
            if (l > 1.0f) off = v3scale(off, 1.2f / l);
            f->target = v3add(bp, v3(off.x, 0, off.z));
        } else if (i >= POS_LF) {
            f->task = FT_BACKUP;
            f->target = v3lerp(f->home, bestPos, 0.45f);
        } else {
            f->task = FT_IDLE;
            f->target = f->ent.pos;
        }
    }
}

void fielding_on_contact(void) {
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    bool cpu = cpu_fielding();
    for (int i = 0; i < NUM_FIELDERS; i++) {
        Fielder *f = &g.f[i];
        float base = cpu ? dp->fielderReact : 0.22f;
        if (i >= POS_1B && i <= POS_SS) base *= 0.7f;   // infielders are set in a ready stance
        f->react = base * (0.8f + rng_float(&g.rng) * 0.4f);
        f->action = 0.0f;
        f->hasBall = false;
        f->holdTime = 0.0f;
        f->throwBase = -1;
        if (i == POS_C) anim_play(&f->ent.anim, ANIM_READY, 0.25f);
    }
    g.holder = -1;
    g.throwTo = -1;
    fielding_assign();
}

int fielding_nearest_to_ball(int exclude) {
    Vec3f b = fielding_ball_ground();
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < NUM_FIELDERS; i++) {
        if (i == exclude) continue;
        float d = v3dist2d(g.f[i].ent.pos, b);
        if (d < bd) {
            bd = d;
            best = i;
        }
    }
    return best;
}

// ---------------------------------------------------------------- outs on the bases
static void check_outs(void) {
    if (g.holder < 0) return;
    Fielder *h = &g.f[g.holder];
    Vec3f P = h->ent.pos;
    for (int i = 0; i < MAX_RUNNERS; i++) {
        Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE) continue;
        if (g.rules.outs >= 3 && (g.cfg.mode == MODE_EXHIBITION || g.cfg.mode == MODE_PITCH_PRACTICE)) return;
        // force play
        if (r->forced) {
            int fb = r->startBase + 1;
            if (r->path < (float)fb && v3dist2d(P, base_pos(fb)) <= 2.8f) {
                runners_record_out(i, true);
                continue;
            }
        }
        // failed retouch (appeal)
        if (r->mustRetouch && r->path != (float)r->startBase && v3dist2d(P, base_pos(r->startBase)) <= 2.8f) {
            runners_record_out(i, false);
            continue;
        }
        // tag
        float frac = r->path - (float)(int)(r->path + 0.5f);
        if (frac < 0) frac = -frac;
        if (frac * BASE_DIST > 1.6f && r->delay <= 0.0f) {
            Vec3f rp = runner_path_pos(r->path);
            if (v3dist2d(P, rp) <= 3.2f) runners_record_out(i, false);
        }
    }
}

// ---------------------------------------------------------------- catching
static void decide_fair_on_touch(void) {
    if (!g.fairDecided && g.ballState == BS_BATTED) {
        g.fairDecided = true;
        g.fair = stadium_is_fair(g.ball.pos);
    }
}

static void catch_ball(int fi) {
    Fielder *f = &g.f[fi];
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    bool cpu = cpu_fielding();
    bool wasThrow = g.ballState == BS_THROWN;
    bool inAir = g.ballState == BS_BATTED && g.airborneSinceContact && !g.ball.landed;
    float sp = ball_speed(&g.ball);
    float pe = 0.004f + (99 - f->pd->fielding) * 0.00018f;
    pe *= cpu ? dp->errorMult : 0.8f;
    if (sp > 120.0f) pe *= 1.8f;
    if (v3len2d(f->vel) > 20.0f) pe *= 1.3f;
    if (wasThrow) pe *= 0.35f;
    if (g.cfg.mode == MODE_HR_DERBY) pe = 0;
    // a ball touched in foul territory before passing the bag is foul
    if (!inAir) decide_fair_on_touch();
    if (rng_float(&g.rng) < pe) {
        // error: bobble
        if (!inAir) decide_fair_on_touch();
        else if (!g.fairDecided) {
            g.fairDecided = true;
            g.fair = stadium_is_fair(g.ball.pos);
        }
        float a = rng_float(&g.rng) * 2.0f * PI_F;
        ball_launch(&g.ball, g.ball.pos, v3(fsin(a) * 12.0f, 4.0f + rng_float(&g.rng) * 4.0f, fcos(a) * 12.0f));
        g.ballState = BS_LOOSE;
        if (g.airborneSinceContact) runners_on_landing();   // dropped fly: runners go
        g.airborneSinceContact = false;
        g.throwTo = -1;
        f->action = 0.6f;
        if (!g.errorOnPlay) {
            g.errorOnPlay = true;
            g.batterBaseAtError = g.run[0].state == RS_ACTIVE ? g.run[0].lastSafe : 0;
        }
        if (!(g.fairDecided && !g.fair)) g.rules.errors[rules_fielding(&g.rules)]++;
        game_set_banner("ERROR!", "", 1.0f);
        g.predTimer = 0.0f;
        return;
    }
    f->hasBall = true;
    f->holdTime = 0.0f;
    f->task = FT_IDLE;
    f->target = f->ent.pos;
    g.holder = fi;
    g.throwTo = -1;
    g.ballState = BS_HELD;
    g.ball.mode = BM_HELD;
    g.ball.vel = v3(0, 0, 0);
    g.showLanding = false;
    float y = g.ball.pos.y;
    f->vel = v3scale(f->vel, 0.3f);
    anim_restart(&f->ent.anim, y > 4.5f ? ANIM_CATCH_HIGH : (y < 1.5f ? ANIM_FIELD_LOW : ANIM_CATCH_HIGH), 0.08f);
    f->action = y < 1.5f ? 0.30f : 0.22f;
    if (inAir) {
        g.caughtFly = true;
        g.fairDecided = true;
        g.fair = true;
        runners_record_out(0, false);
        runners_on_catch();
    }
}

static void try_catches(void) {
    if (g.ballState != BS_BATTED && g.ballState != BS_THROWN && g.ballState != BS_LOOSE) return;
    Vec3f b = g.ball.pos;
    if (b.y > 7.6f || b.y < -0.5f) return;
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < NUM_FIELDERS; i++) {
        Fielder *f = &g.f[i];
        if (f->react > 0.0f || f->action > 0.0f) continue;
        if (g.ballState == BS_THROWN && g.f[i].hasBall) continue;
        float reach = (b.y > 5.5f) ? 2.6f : (b.y < 2.5f ? 3.8f : 3.2f);
        if (i == POS_P || i == POS_C) reach -= 0.6f;
        else if (f->task == FT_CHASE && v3len2d(f->vel) > 15.0f) reach += 1.4f;   // diving / lunging
        if (g.ballState == BS_THROWN && i == g.throwTo) reach = 3.6f;
        float d = v3dist2d(f->ent.pos, b);
        if (d <= reach && d < bd) {
            bd = d;
            best = i;
        }
    }
    // the thrower can't catch his own throw right after release
    if (best >= 0) catch_ball(best);
}

// ---------------------------------------------------------------- throwing
bool fielding_throw(int fi, int base) {
    Fielder *f = &g.f[fi];
    if (!f->hasBall || f->throwBase >= 0) return false;
    base &= 3;
    int rcv = fielding_cover_fielder(base);
    if (rcv == fi || v3dist2d(f->ent.pos, base_pos(base)) < 6.0f) {
        // take it there yourself
        f->task = FT_TO_BASE;
        f->coverBase = base;
        f->target = base_pos(base);
        return true;
    }
    f->throwBase = base;
    float armQuick = fielding_release_time(f, v3dist2d(f->ent.pos, base_pos(base)));
    f->throwRelease = armQuick;
    f->action = armQuick + 0.25f;
    f->ent.heading = face_toward(f->ent.pos, base_pos(base));
    anim_restart(&f->ent.anim, fi == POS_C ? ANIM_CATCHER_THROW : ANIM_THROW, 0.06f);
    return true;
}

static void release_throw(int fi) {
    Fielder *f = &g.f[fi];
    int base = f->throwBase;
    f->throwBase = -1;
    if (!f->hasBall) return;
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    int rcv = fielding_cover_fielder(base);
    Vec3f from = f->ent.handR;
    if (from.y < 3.0f || from.y > 8.0f) from = v3add(f->ent.pos, v3(0, 5.5f, 0));
    Vec3f to = v3add(base_pos(base), v3(0, 3.8f, 0));
    // lead the receiver slightly if he is still far from the bag
    float rd = v3dist2d(g.f[rcv].ent.pos, base_pos(base));
    if (rd > 8.0f) to = v3add(v3lerp(base_pos(base), g.f[rcv].ent.pos, 0.35f), v3(0, 3.8f, 0));
    float dist = v3dist2d(from, to);
    float speed = fielding_throw_speed_for(f, dist);
    float pe = (0.004f + (99 - f->pd->arm) * 0.00012f + (99 - f->pd->fielding) * 0.00012f) * (dist / 120.0f + 0.5f);
    pe *= cpu_fielding() ? dp->errorMult : 0.8f;
    if (rng_float(&g.rng) < pe) {
        float side = rng_signed(&g.rng) < 0 ? -1.0f : 1.0f;
        to = v3add(to, v3(side * (7.0f + rng_float(&g.rng) * 6.0f), rng_float(&g.rng) * 4.0f, side * 5.0f));
        if (!g.errorOnPlay) {
            g.errorOnPlay = true;
            g.batterBaseAtError = g.run[0].state == RS_ACTIVE ? g.run[0].lastSafe : 0;
        }
        g.rules.errors[rules_fielding(&g.rules)]++;
        game_set_banner("THROWING ERROR!", "", 1.0f);
    }
    Vec3f v = ball_solve_throw(from, to, speed);
    ball_launch_throw(&g.ball, from, v);
    g.ballState = BS_THROWN;
    g.holder = -1;
    g.throwTo = rcv;
    g.throwBase = base;
    f->hasBall = false;
    f->holdTime = 0.0f;
    f->action = 0.25f;   // follow-through: cannot catch own throw
    f->task = FT_IDLE;
    f->target = f->ent.pos;
    // receiver hurries to the bag
    Fielder *r = &g.f[rcv];
    if (!r->hasBall) {
        r->task = FT_COVER;
        r->coverBase = base;
        r->target = base_pos(base);
        r->react = 0.0f;
    }
    g.predTimer = 0.0f;
}

// ---------------------------------------------------------------- movement
static void move_fielder(Fielder *f, Vec3f desiredVel, float dt) {
    const float accel = 30.0f;
    Vec3f dv = v3sub(desiredVel, f->vel);
    float l = v3len2d(dv);
    float maxDv = accel * dt;
    if (l > maxDv) dv = v3scale(dv, maxDv / l);
    f->vel = v3add(f->vel, v3(dv.x, 0, dv.z));
    f->ent.pos.x += f->vel.x * dt;
    f->ent.pos.z += f->vel.z * dt;
    f->ent.pos.y = stadium_ground_height(f->ent.pos);
    // keep inside the park
    float r = v3len2d(f->ent.pos);
    float phi = stadium_spray_angle(f->ent.pos);
    float lim = stadium_fence_dist(phi) - 2.0f;
    if (stadium_is_fair(f->ent.pos) && r > lim) {
        f->ent.pos.x *= lim / r;
        f->ent.pos.z *= lim / r;
    }
}

static Vec3f seek(const Fielder *f, Vec3f target) {
    Vec3f d = v3sub(target, f->ent.pos);
    d.y = 0;
    float l = v3len2d(d);
    if (l < 0.3f) return v3(0, 0, 0);
    float sp = f->topSpeed;
    float brake = fsqrt(2.0f * 26.0f * l);   // arrive: slow down in time to stop on the spot
    if (brake < sp) sp = brake;
    return v3scale(d, sp / l);
}

// full speed until right on top of the spot (chasing a moving ball)
static Vec3f seek_fast(const Fielder *f, Vec3f target) {
    Vec3f d = v3sub(target, f->ent.pos);
    d.y = 0;
    float l = v3len2d(d);
    if (l < 0.3f) return v3(0, 0, 0);
    float sp = f->topSpeed;
    float brake = fsqrt(2.0f * 34.0f * l);
    if (brake < sp) sp = brake;
    return v3scale(d, sp / l);
}

static Vec3f user_move_dir(bool *any) {
    // "forward" is the camera's view direction on the ground, or (field-relative
    // setting) always toward center field as seen from home plate
    float fx = g.cam.curTarget.x - g.cam.curPos.x, fz = g.cam.curTarget.z - g.cam.curPos.z;
    if (g.cfg.fieldArrows) { fx = 0; fz = 1; }
    float l = fsqrt(fx * fx + fz * fz);
    if (l < 0.01f) { fx = 0; fz = 1; l = 1; }
    fx /= l;
    fz /= l;
    float rx = fz, rz = -fx;
    float mx = 0, mz = 0;
    if (btn_down(BTN_UP)) { mx += fx; mz += fz; }
    if (btn_down(BTN_DOWN)) { mx -= fx; mz -= fz; }
    if (btn_down(BTN_RIGHT)) { mx += rx; mz += rz; }
    if (btn_down(BTN_LEFT)) { mx -= rx; mz -= rz; }
    float ml = fsqrt(mx * mx + mz * mz);
    *any = ml > 0.01f;
    if (!*any) return v3(0, 0, 0);
    return v3(mx / ml, 0, mz / ml);
}

static void cpu_holder_decide(int fi, float dt) {
    Fielder *f = &g.f[fi];
    const DiffParams *dp = diff_params(g.cfg.difficulty);
    bool user = f->userControlled;
    float wait = user ? 1.5f : (0.10f + (cpu_fielding() ? dp->throwDelay : 0.05f));
    if (f->holdTime < wait || f->action > 0.0f || f->task == FT_TO_BASE) return;
    float margin;
    int choice = ai_choose_throw(fi, &margin);
    if (choice >= 0 && choice < 4) {
        fielding_throw(fi, choice);
    } else if (choice >= 10 && choice < 14) {
        f->task = FT_TO_BASE;
        f->coverBase = choice - 10;
        f->target = base_pos(choice - 10);
    } else if (choice >= 20) {
        int ri = choice - 20;
        f->task = FT_CHASE;
        f->target = runner_path_pos(g.run[ri].path);
    } else {
        f->task = FT_IDLE;
        f->target = f->ent.pos;
    }
    (void)dt;
}

static void user_holder_input(int fi) {
    Fielder *f = &g.f[fi];
    if (f->action > 0.0f || f->throwBase >= 0) return;
    int base = -1;
    if (btn_pressed(BTN_1)) base = 1;
    else if (btn_pressed(BTN_2)) base = 2;
    else if (btn_pressed(BTN_3)) base = 3;
    else if (btn_pressed(BTN_4) || btn_pressed(BTN_0)) base = 0;
    if (base >= 0) {
        fielding_throw(fi, base);
        return;
    }
    if (btn_pressed(BTN_A)) {
        float margin;
        int choice = ai_choose_throw(fi, &margin);
        if (choice >= 0 && choice < 4) fielding_throw(fi, choice);
        else if (choice >= 10 && choice < 14) fielding_throw(fi, choice - 10);
        else fielding_throw(fi, 2);
    }
}

void fielding_update(float dt) {
    // prediction refresh while the ball is free
    if (g.ballState == BS_BATTED || g.ballState == BS_LOOSE || g.ballState == BS_THROWN) {
        g.predTimer -= dt;
        g.predAge += dt;
        if (g.predTimer <= 0.0f && g.ballState != BS_THROWN) fielding_assign();
    }
    bool userField = g.cfg.user[rules_fielding(&g.rules)] && g.cfg.mode != MODE_HR_DERBY;
    // pick the user's fielder
    if (userField) {
        int want = g.userFielder;
        if (g.holder >= 0) want = g.holder;
        else if (g.ballState == BS_THROWN && g.throwTo >= 0) want = g.throwTo;
        else if (want < 0 || g.f[want].task != FT_CHASE) want = g.chaser;
        if (btn_pressed(BTN_MENU) && g.holder < 0) {
            int alt = fielding_nearest_to_ball(want);
            if (alt >= 0) want = alt;
        }
        g.userFielder = want;
    } else {
        g.userFielder = -1;
    }
    for (int i = 0; i < NUM_FIELDERS; i++) g.f[i].userControlled = (i == g.userFielder);

    for (int i = 0; i < NUM_FIELDERS; i++) {
        Fielder *f = &g.f[i];
        if (f->react > 0.0f) {
            f->react -= dt;
            move_fielder(f, v3(0, 0, 0), dt);
            continue;
        }
        if (f->action > 0.0f) {
            f->action -= dt;
            if (f->throwBase >= 0) {
                f->throwRelease -= dt;
                if (f->throwRelease <= 0.0f) release_throw(i);
            }
            move_fielder(f, v3(0, 0, 0), dt);
            continue;
        }
        Vec3f want = v3(0, 0, 0);
        if (f->task == FT_CHASE && g.holder < 0) {
            // track the ball once it's close / slow
            Vec3f bg = fielding_ball_ground();
            if (v3dist2d(f->ent.pos, bg) < 25.0f && g.ball.pos.y < 8.0f) {
                // cut off the ball's line: foot of the perpendicular on its ground ray
                float vx = g.ball.vel.x, vz = g.ball.vel.z;
                float vl = fsqrt(vx * vx + vz * vz);
                if (vl > 2.0f) {
                    vx /= vl;
                    vz /= vl;
                    float along = (f->ent.pos.x - bg.x) * vx + (f->ent.pos.z - bg.z) * vz;
                    if (along < 0) along = 0;
                    f->target = v3(bg.x + vx * along, 0, bg.z + vz * along);
                } else {
                    f->target = bg;
                }
            }
            want = seek_fast(f, f->target);
        } else if (f->task == FT_CHASE && g.holder == i) {
            want = seek(f, f->target);   // chasing a runner with the ball
            int ri = -1;
            float bd = 1e9f;
            for (int k = 0; k < MAX_RUNNERS; k++)
                if (g.run[k].state == RS_ACTIVE) {
                    float d = v3dist2d(runner_path_pos(g.run[k].path), f->ent.pos);
                    if (d < bd) { bd = d; ri = k; }
                }
            if (ri >= 0) f->target = runner_path_pos(g.run[ri].path);
        } else if (f->task != FT_IDLE) {
            want = seek(f, f->target);
        }
        if (f->userControlled) {
            bool any;
            Vec3f d = user_move_dir(&any);
            if (any) want = v3scale(d, f->topSpeed);
            else if (!g.cfg.fieldAssist && !(f->hasBall && f->task == FT_TO_BASE)) want = v3(0, 0, 0);
        }
        move_fielder(f, want, dt);
        if (f->hasBall) {
            f->holdTime += dt;
            if (f->userControlled) {
                user_holder_input(i);
                if (g.cfg.fieldAssist) cpu_holder_decide(i, dt);
            } else {
                cpu_holder_decide(i, dt);
            }
            if (f->task == FT_TO_BASE && v3dist2d(f->ent.pos, f->target) < 1.0f) f->task = FT_IDLE;
        }
    }
    try_catches();
    check_outs();
    // a thrown ball that got past its target becomes loose
    if (g.ballState == BS_THROWN && g.throwTo >= 0) {
        Vec3f b = g.ball.pos;
        Vec3f r = g.f[g.throwTo].ent.pos;
        Vec3f toR = v3sub(r, b);
        float along = toR.x * g.ball.vel.x + toR.z * g.ball.vel.z;
        if (g.ball.onGround || g.ball.bounces > 0 || (along < 0 && v3dist2d(b, r) > 4.0f)) {
            g.ballState = BS_LOOSE;
            g.throwTo = -1;
            fielding_assign();
        }
    }
    if (g.ballState == BS_HELD && g.holder >= 0) {
        g.ball.pos = g.f[g.holder].ent.handR;
        if (g.ball.pos.y < 0.5f) g.ball.pos.y = 0.5f;
    }
}

void fielding_update_entities(float dt) {
    for (int i = 0; i < NUM_FIELDERS; i++) {
        Fielder *f = &g.f[i];
        PlayerEntity *e = &f->ent;
        float sp = v3len2d(f->vel);
        e->moveSpeed = sp;
        if (f->action <= 0.0f) {
            if (sp > 3.0f) {
                anim_play(&e->anim, ANIM_RUN, 0.15f);
                e->heading = fatan2(f->vel.x, f->vel.z);
            } else if (g.phase == PH_LIVE) {
                if (e->anim.clip == ANIM_RUN || anim_finished(&e->anim)) anim_play(&e->anim, ANIM_READY, 0.2f);
                Vec3f look = g.ball.pos;
                float h = face_toward(e->pos, look);
                e->heading = e->heading + wrap_pi(h - e->heading) * fclamp(dt * 8.0f, 0, 1);
            }
        }
        player_update(e, dt);
    }
}
