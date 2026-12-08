// RETRO DIAMOND 9 - batting.cpp
// Timing-based contact model. The swing reaches the contact point 0.20 s
// after it starts (matches the BAT_SWING animation event). The timing error
// steers the spray angle (early = pull, late = opposite field), the vertical
// bat-to-ball offset sets the launch angle, and both - with bat speed from the
// power rating and pitch speed - determine the exit velocity. The result is a
// launch vector fed into the ball physics; hit type is never rolled randomly.
#include "game_state.h"

#define SWING_CONTACT 0.20f

void swing_reset(Swing *s) {
    s->started = false;
    s->start = 0;
    s->power = false;
    s->aim = 0;
    s->resolved = false;
    s->contact = false;
    s->foulTip = false;
    s->timingErr = 0;
    s->vertErr = 0;
    s->exitMph = s->launchDeg = s->sprayDeg = s->quality = 0;
    s->checked = false;
}

const char *swing_timing_text(float e, float perfectWin) {
    float a = e < 0 ? -e : e;
    if (a <= perfectWin) return "PERFECT";
    if (a <= perfectWin * 2.6f) return e < 0 ? "GOOD (EARLY)" : "GOOD (LATE)";
    if (a <= 0.075f) return e < 0 ? "EARLY" : "LATE";
    return e < 0 ? "WAY EARLY" : "WAY LATE";
}

void swing_resolve(Swing *s, const Pitch *p, const PlayerData *b, bool lefty, bool user, int batMode, float pciX,
                   float pciY, const DiffParams *dp, Rng *rng, float timeScale) {
    s->resolved = true;
    s->contact = false;
    float e = (s->start + SWING_CONTACT) - p->contactTime;
    // timing windows are defined in real seconds; scale with the pitch time scale
    float win = (user ? dp->userWindow : 0.10f) / timeScale;
    if (s->power) win *= 0.8f;
    s->timingErr = e * timeScale;
    float ae = e < 0 ? -e : e;
    if (ae > win) return;   // whiff on timing
    float tc = fclamp(s->start + SWING_CONTACT, 0.0f, p->catchTime);
    Vec3f bp = pitch_pos_at(p, tc);
    // distance outside the zone makes solid contact harder
    float out = 0.0f;
    float ax = bp.x < 0 ? -bp.x : bp.x;
    if (ax > ZONE_HALF_W) out = ax - ZONE_HALF_W;
    if (bp.y < ZONE_BOT && ZONE_BOT - bp.y > out) out = ZONE_BOT - bp.y;
    if (bp.y > ZONE_TOP && bp.y - ZONE_TOP > out) out = bp.y - ZONE_TOP;
    float qh = 1.0f;
    float d;
    if (user && batMode == BATMODE_ZONE) {
        float w = (0.42f + b->contact * 0.0025f) * dp->userPci;
        float h = w * 0.75f;
        float dx = bp.x - pciX, dy = bp.y - pciY;
        if (dx < -w || dx > w || dy < -h || dy > h) return;   // missed with the PCI
        d = dy * (0.20f / h) + 0.02f + rng_gauss(rng) * 0.025f;
        qh = 1.0f - (dx * dx) / (w * w) * 0.6f;
    } else {
        float sigma = (user ? 0.135f - b->contact * 0.0005f : 0.150f - b->contact * 0.0005f);
        if (s->power) sigma *= 1.25f;
        if (p->type == PITCH_CB) sigma += 0.030f;
        if (p->type == PITCH_CH) sigma += 0.020f;
        sigma += out * 0.30f;
        float aimOff = 0.010f + s->aim * 0.075f;
        d = aimOff + rng_gauss(rng) * sigma;
    }
    s->vertErr = d;
    if (d > 0.21f || d < -0.21f) return;   // swung over / under it
    s->contact = true;
    bool tipped = d > 0.19f || d < -0.18f;   // just nicked it
    float xr = ae / win;
    float qt = 1.0f - xr * fsqrt(xr);
    float dv = d - 0.05f;   // sweet spot: ~20 deg launch
    float qv = 1.0f - (dv * dv) / (0.25f * 0.25f) * 0.9f;
    float q = qv * qh;
    // q_t^0.8 without powf: blend of q_t and sqrt(q_t)
    q *= 0.6f * qt + 0.4f * fsqrt(qt);
    q = fclamp(q, 0.0f, 1.0f);
    s->quality = q;
    float vbat = 60.0f + b->power * 0.20f + (s->power ? 5.0f : 0.0f);
    float vpitch = p->mph * 0.92f;
    float ev = (0.2f * vpitch + 1.2f * vbat) * (0.45f + 0.55f * q);
    float launch = 9.0f + 225.0f * d + rng_gauss(rng) * 3.0f;
    float sprayR = (e * timeScale) * 1050.0f - 3.0f + rng_gauss(rng) * 8.0f;
    if (ae > win * 0.82f || tipped) {
        // barely touched it: foul tip / foul back into the screen or the stands
        s->foulTip = true;
        sprayR = (e < 0 ? -1.0f : 1.0f) * (100.0f + rng_float(rng) * 60.0f);
        launch = 10.0f + rng_float(rng) * 45.0f;
        ev *= 0.55f;
    }
    float spray = lefty ? -sprayR : sprayR;
    s->exitMph = ev;
    s->launchDeg = launch;
    s->sprayDeg = spray;
}

Vec3f swing_launch_velocity(const Swing *s) {
    float v = mph_to_fps(s->exitMph);
    float th = s->launchDeg * DEG2RAD, ph = s->sprayDeg * DEG2RAD;
    float c = fcos(th);
    return v3(v * c * fsin(ph), v * fsin(th), v * c * fcos(ph));
}
