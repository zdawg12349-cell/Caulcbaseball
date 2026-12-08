// RETRO DIAMOND 9 - teams.cpp
#include "teams.h"
#include "../engine/rasterizer.h"

const TeamData *team_get(int index) {
    if (index < 0 || index >= TEAM_COUNT) index = 0;
    return &kTeams[index];
}

int team_count(void) { return TEAM_COUNT; }

static uint16_t c3(const uint8_t *c) { return rgb565(c[0], c[1], c[2]); }

Uniform team_uniform(int t, bool home, int skin) {
    const TeamData *d = team_get(t);
    Uniform u;
    if (home) {
        u.jersey = c3(d->jersey);
        u.pants = c3(d->pants);
    } else {
        // road uniforms: light gray jersey with team-colored trim feel via accent
        u.jersey = c3(d->jersey);
        u.pants = rgb565(170, 170, 176);
    }
    u.cap = c3(d->cap);
    u.accent = c3(d->accent);
    u.helmet = c3(d->cap);
    u.skin = uniform_skin(skin);
    return u;
}

const PlayerData *team_batter(int t, int slot, int pitcherIdx) {
    const TeamData *d = team_get(t);
    if (slot < 0 || slot > 8) slot = 0;
    if (d->batters[slot].pos == 1) {
        // pitcher's spot: use the current pitcher's identity, keep the batting attributes
        (void)pitcherIdx;
    }
    return &d->batters[slot];
}

const PlayerData *team_fielder(int t, int pos, int pitcherIdx) {
    const TeamData *d = team_get(t);
    if (pos == 1) {
        if (pitcherIdx < 0 || pitcherIdx > 2) pitcherIdx = 0;
        return &d->pitchers[pitcherIdx];
    }
    for (int i = 0; i < 9; i++)
        if (d->batters[i].pos == pos) return &d->batters[i];
    return &d->batters[0];
}

static int avg_of(int t, int which) {
    const TeamData *d = team_get(t);
    int s = 0, n = 0;
    for (int i = 0; i < 9; i++) {
        const PlayerData &p = d->batters[i];
        if (p.pos == 1) continue;
        switch (which) {
        case 0: s += (p.contact * 5 + p.power * 4 + p.eye) / 10; break;
        case 1: s += (p.fielding * 6 + p.arm * 4) / 10; break;
        default: s += p.speed; break;
        }
        n++;
    }
    return n ? s / n : 50;
}

int team_rating_batting(int t) { return avg_of(t, 0); }
int team_rating_defense(int t) { return avg_of(t, 1); }
int team_rating_speed(int t) { return avg_of(t, 2); }
int team_rating_pitching(int t) {
    const TeamData *d = team_get(t);
    int s = 0;
    for (int i = 0; i < 3; i++) {
        const PlayerData &p = d->pitchers[i];
        s += (p.velocity * 4 + p.control * 4 + p.movement * 2) / 10 * (i == 0 ? 2 : 1);
    }
    return s / 4;
}
int team_rating_overall(int t) {
    return (team_rating_batting(t) * 35 + team_rating_pitching(t) * 35 + team_rating_defense(t) * 20 +
            team_rating_speed(t) * 10) / 100;
}
