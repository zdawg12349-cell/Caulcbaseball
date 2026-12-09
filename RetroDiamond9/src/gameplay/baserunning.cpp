// RETRO DIAMOND 9 - baserunning.cpp
// Runners move along the 360-ft base path as a single scalar `path`
// (0 = home, 1 = first, 2 = second, 3 = third, 4 = scored). Handles force
// status, half-way leads on fly balls, tagging up and retouching after a
// catch, scoring, and extra-base decisions (AI, or user overrides).
#include "baserunning.h"
#include "../entities/stadium.h"

Vec3f runner_path_pos(float path) {
    if (path <= 0.0f) return kBasePos[0];
    if (path >= 4.0f) return kBasePos[0];
    int i = (int)path;
    float f = path - (float)i;
    return v3lerp(kBasePos[i], kBasePos[(i + 1) & 3], f);
}

static float path_heading(float path, int dir) {
    int i = (int)path;
    if (i > 3) i = 3;
    if (i < 0) i = 0;
    Vec3f a = kBasePos[i], b = kBasePos[(i + 1) & 3];
    Vec3f d = v3sub(b, a);
    if (dir < 0) d = v3scale(d, -1.0f);
    return fatan2(d.x, d.z);
}

static void runner_make(int ri, int slot, float path) {
    Runner *r = &g.run[ri];
    int bt = game_batting_team();
    const PlayerData *pd = team_batter(bt, slot, g.rules.curPitcher[g.rules.half]);
    Uniform u = team_uniform(bt, g.rules.half == TEAM_HOME, pd->skin);
    player_init(&r->ent, runner_path_pos(path), path_heading(path, 1), &u, GEAR_HELMET, false, ANIM_IDLE);
    r->slot = slot;
    r->state = RS_ACTIVE;
    r->path = path;
    r->target = (int)path;
    r->startBase = (int)path;
    r->lastSafe = (int)path;
    r->forced = false;
    r->mustRetouch = false;
    r->holdTag = false;
    r->reachedFirst = path >= 1.0f;
    r->speed = 21.0f + pd->speed * 0.075f;
    r->delay = 0.0f;
    r->scoreTime = -1.0f;
    r->userGo = false;
    r->holdAt = -1.0f;
}

void runners_clear(void) {
    for (int i = 0; i < MAX_RUNNERS; i++) {
        g.run[i].state = RS_NONE;
        g.run[i].ent.visible = false;
    }
}

void runners_setup_from_bases(void) {
    runners_clear();
    for (int b = 1; b <= 3; b++) {
        if (g.rules.bases[b - 1] >= 0) {
            runner_make(b, g.rules.bases[b - 1], (float)b);
            anim_play(&g.run[b].ent.anim, ANIM_LEADOFF, 0.0f);
        }
    }
}

int runner_at_base(int base) {
    for (int i = 0; i < MAX_RUNNERS; i++) {
        const Runner *r = &g.run[i];
        if (r->state == RS_ACTIVE && r->path == (float)base && r->target == base) return i;
    }
    return -1;
}

float runner_time_to(const Runner *r, int base) {
    float d = (float)base - r->path;
    if (d < 0) d = -d;
    return d * BASE_DIST / r->speed + (r->delay > 0 ? r->delay : 0.0f);
}

static bool active(int i) { return g.run[i].state == RS_ACTIVE; }

void runners_on_contact(bool flyBall) {
    // batter-runner
    int slot = g.rules.batter[g.rules.half];
    runner_make(0, slot, 0.0f);
    Runner *br = &g.run[0];
    br->ent = g.batter;          // continue from the batter's current pose/animation
    br->ent.gear = GEAR_HELMET;
    br->target = 1;
    br->forced = true;
    br->delay = 0.35f;
    br->reachedFirst = false;
    // force chain
    bool f1 = active(1), f2 = f1 && active(2), f3 = f2 && active(3);
    if (f1) g.run[1].forced = true;
    if (f2) g.run[2].forced = true;
    if (f3) g.run[3].forced = true;
    bool twoOuts = g.rules.outs >= 2;
    float throughDist = v3len2d(g.interceptPos);
    for (int b = 1; b <= 3; b++) {
        if (!active(b)) continue;
        Runner *r = &g.run[b];
        r->delay = 0.05f;
        r->holdAt = -1.0f;
        r->holdTag = false;
        if (twoOuts) {
            r->target = b + 1;
            continue;
        }
        if (flyBall) {
            bool deep = throughDist > 235.0f;
            if (deep && (b == 3 || (b == 2 && throughDist > 290.0f))) {
                r->holdTag = true;    // tag up
                r->target = b;
            } else {
                r->target = b + 1;
                r->holdAt = (float)b + (r->forced ? 0.45f : 0.35f);
            }
            continue;
        }
        if (r->forced) {
            r->target = b + 1;
        } else if (throughDist > 150.0f) {
            r->target = b + 1;     // ball through the infield
        } else if (b == 2 && g.sprayDeg > 12.0f) {
            r->target = 3;         // grounder to the right side moves the runner over
        } else {
            r->target = b;         // hold
        }
    }
}

void runners_on_catch(void) {
    for (int i = 1; i < MAX_RUNNERS; i++) {
        Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE) continue;
        r->forced = false;
        r->holdAt = -1.0f;
        if (r->path > (float)r->startBase + 0.001f || r->scoreTime >= 0) {
            r->mustRetouch = true;
            r->target = r->startBase;
            r->userGo = false;
        } else {
            // on the bag: tag up and maybe go
            r->holdTag = false;
            if (ai_runner_should_advance(r)) r->target = r->startBase + 1;
        }
    }
}

void runners_on_landing(void) {
    for (int i = 0; i < MAX_RUNNERS; i++) {
        Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE) continue;
        r->holdAt = -1.0f;
        r->holdTag = false;
        if (r->target <= r->startBase && !r->mustRetouch) r->target = r->startBase + 1;
    }
}

void runners_record_out(int ri, bool force) {
    Runner *r = &g.run[ri];
    if (r->state != RS_ACTIVE) return;
    r->state = RS_OUT;
    r->ent.visible = false;
    // the call goes where the out was made: the catch for a fly ball,
    // otherwise the runner (tag) or the bag (force)
    Vec3f at = runner_path_pos(r->path);
    if (ri == 0 && g.caughtFly && g.holder >= 0) at = g.f[g.holder].ent.pos;
    else if (force) at = kBasePos[(r->startBase + 1) & 3];
    game_add_call(at, true);
    g.outsThisPlay++;
    bool batterBeforeFirst = (ri == 0 && !r->reachedFirst);
    if (ri == 0) {
        g.batterOut = true;
        for (int i = 1; i < MAX_RUNNERS; i++) g.run[i].forced = false;
    } else {
        if (force) g.forceOutOnPlay = true;
        for (int i = 1; i < MAX_RUNNERS; i++)
            if (g.run[i].startBase > r->startBase) g.run[i].forced = false;
    }
    if (g.cfg.mode == MODE_EXHIBITION || g.cfg.mode == MODE_PITCH_PRACTICE) {
        if (g.rules.outs < 3) {
            rules_out(&g.rules);
            if (g.rules.outs >= 3) {
                g.thirdOutForce = force || batterBeforeFirst;
                g.thirdOutTime = g.playTime;
            }
        }
    }
}

static bool base_taken_ahead(int ri, int base) {
    for (int i = 0; i < MAX_RUNNERS; i++) {
        if (i == ri || !active(i)) continue;
        const Runner *o = &g.run[i];
        // another runner standing on / heading to that base and not leaving it
        if (o->path > g.run[ri].path && (o->target == base || ((int)o->path == base && o->target <= base)))
            return true;
    }
    return false;
}

void runners_user_advance(int dir) {
    for (int i = MAX_RUNNERS - 1; i >= 0; i--) {
        Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE || r->mustRetouch) continue;
        if (dir > 0) {
            r->holdTag = false;
            r->holdAt = -1.0f;
            if (r->target < 4 && r->path >= (float)r->target - 0.5f && !base_taken_ahead(i, r->target + 1)) {
                r->target++;
                r->userGo = true;
            }
        } else {
            if (r->forced || i == 0) continue;
            int back = (int)r->path;
            if ((float)back == r->path && r->target > back) back = (int)r->path;
            if (r->target > back) {
                r->target = back < r->lastSafe ? r->lastSafe : back;
                if (r->target > (int)r->path + 1) r->target = (int)r->path;
                r->userGo = false;
            }
        }
    }
}

bool runners_all_stopped(void) {
    for (int i = 0; i < MAX_RUNNERS; i++) {
        const Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE) continue;
        if (r->delay > 0.0f) return false;
        if (r->path != (float)r->target) return false;
        if (r->holdTag && g.ballState == BS_BATTED && g.airborneSinceContact) return false;
    }
    return true;
}

// A base is contested when the ball is on its way there or a fielder has it
// (or is about to) near the bag: reaching it then gets a SAFE call.
static bool base_contested(int k) {
    if (g.phase != PH_LIVE) return false;
    Vec3f bp = kBasePos[k & 3];
    if (g.ballState == BS_THROWN && (g.throwBase & 3) == (k & 3)) return true;
    if (g.holder >= 0 && v3dist2d(g.f[g.holder].ent.pos, bp) < 30.0f) return true;
    if ((g.ballState == BS_LOOSE || (g.ballState == BS_BATTED && !g.airborneSinceContact)) &&
        v3dist2d(g.ball.pos, bp) < 30.0f)
        return true;
    return false;
}

static void touch_base(int ri, int k) {
    Runner *r = &g.run[ri];
    if (k > r->lastSafe && !r->mustRetouch && base_contested(k)) game_add_call(kBasePos[k & 3], false);
    if (k == 1 && ri == 0) r->reachedFirst = true;
    if (!r->mustRetouch && k > r->lastSafe) r->lastSafe = k;
    if (r->forced && k >= r->startBase + 1) r->forced = false;
    if (k == 4) {
        r->state = RS_SCORED;
        r->scoreTime = g.playTime;
        r->ent.visible = false;
    }
}

void runners_update(float dt) {
    for (int i = 0; i < MAX_RUNNERS; i++) {
        Runner *r = &g.run[i];
        if (r->state != RS_ACTIVE) continue;
        if (r->delay > 0.0f) {
            r->delay -= dt;
            r->ent.moveSpeed = 0;
            continue;
        }
        int target = r->target;
        if (r->mustRetouch) target = r->startBase;
        float goal = (float)target;
        if (r->holdAt >= 0.0f && goal > r->holdAt && r->path <= r->holdAt) goal = r->holdAt;
        float step = r->speed * dt / BASE_DIST;
        float before = r->path;
        if (r->path < goal) {
            r->path += step;
            if (r->path > goal) r->path = goal;
            // touched bases
            for (int k = (int)before + 1; k <= (int)r->path; k++) {
                if ((float)k <= r->path) touch_base(i, k);
                if (r->state != RS_ACTIVE) break;
            }
        } else if (r->path > goal) {
            r->path -= step;
            if (r->path < goal) r->path = goal;
        }
        if (r->state != RS_ACTIVE) continue;
        if (r->mustRetouch && r->path == (float)r->startBase) {
            r->mustRetouch = false;
            r->lastSafe = r->startBase;
            r->target = r->startBase;
            if (ai_runner_should_advance(r)) r->target = r->startBase + 1;
        }
        // approaching / at the target base: decide whether to round it and keep going
        if (r->path >= (float)r->target - 0.25f && r->path <= (float)r->target && r->target < 4 && r->holdAt < 0 &&
            !r->holdTag && !r->mustRetouch && g.phase == PH_LIVE) {
            bool go = false;
            if (r->userGo && g.userBatting) {
                go = false;   // user runners stop where the user sent them
                r->userGo = false;
            } else if (!g.userBatting || g.cfg.autoRun) {
                go = ai_runner_should_advance(r);
            }
            if (go && !base_taken_ahead(i, r->target + 1)) r->target++;
        }
        // entity
        Vec3f p = runner_path_pos(r->path);
        float moving = (r->path != before) ? r->speed : 0.0f;
        int dir = r->path >= before ? 1 : -1;
        if (moving > 0) r->ent.heading = path_heading(r->path, dir);
        r->ent.pos = p;
        r->ent.moveSpeed = moving;
        if (moving <= 0 && r->ent.anim.clip == ANIM_RUN) anim_play(&r->ent.anim, ANIM_IDLE, 0.2f);
        if (moving > 0 && r->ent.anim.clip != ANIM_RUN) anim_play(&r->ent.anim, ANIM_RUN, 0.15f);
    }
}
