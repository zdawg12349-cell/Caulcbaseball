// RETRO DIAMOND 9 - baseball_rules.cpp
#include "baseball_rules.h"
#include <stdio.h>
#include <string.h>

void rules_init(RulesState *s, int innings) {
    memset(s, 0, sizeof(*s));
    s->inning = 1;
    s->half = 0;
    s->maxInnings = innings < 1 ? 9 : innings;
    s->bases[0] = s->bases[1] = s->bases[2] = -1;
    s->winner = -1;
}

static PitcherStats *cur_pitcher(RulesState *s) {
    int f = rules_fielding(s);
    return &s->pit[f][s->curPitcher[f]];
}

PitchResult rules_pitch(RulesState *s, CallType call) {
    if (s->gameOver || s->halfOver) return PR_CONTINUE;
    cur_pitcher(s)->pitches++;
    switch (call) {
    case CALL_BALL:
        s->balls++;
        if (s->balls >= 4) {
            BatterStats &b = s->bat[s->half][s->batter[s->half]];
            b.bb++;
            cur_pitcher(s)->bb++;
            rules_walk(s);
            return PR_WALK;
        }
        break;
    case CALL_STRIKE_LOOKING:
    case CALL_STRIKE_SWINGING:
        s->strikes++;
        if (s->strikes >= 3) {
            BatterStats &b = s->bat[s->half][s->batter[s->half]];
            b.ab++;
            b.k++;
            cur_pitcher(s)->k++;
            rules_out(s);
            return PR_STRIKEOUT;
        }
        break;
    case CALL_FOUL:
        if (s->strikes < 2) s->strikes++;   // a foul is never strike three
        break;
    }
    return PR_CONTINUE;
}

int rules_walk(RulesState *s) {
    int slot = s->batter[s->half];
    int runs = 0;
    if (s->bases[0] >= 0) {
        if (s->bases[1] >= 0) {
            if (s->bases[2] >= 0) {
                // bases loaded: runner from third scores
                s->bat[s->half][s->bases[2]].r++;
                runs = 1;
            }
            s->bases[2] = s->bases[1];
        }
        s->bases[1] = s->bases[0];
    }
    s->bases[0] = (int8_t)slot;
    if (runs) rules_runs(s, runs, slot);
    return runs;
}

void rules_out(RulesState *s) {
    if (s->gameOver || s->halfOver) return;
    s->outs++;
    cur_pitcher(s)->outs++;
    if (s->outs >= 3) {
        s->halfOver = true;
        rules_check_game_end(s);
    }
}

void rules_runs(RulesState *s, int n, int rbiBatterSlot) {
    if (s->gameOver || n <= 0) return;
    int t = s->half;
    // Walk-off: in the bottom of the last (or an extra) inning, the game ends the
    // moment the home team takes the lead (runs beyond the winning run don't count,
    // home runs are handled by the caller scoring all runners at once).
    s->score[t] += n;
    int idx = s->inning - 1;
    if (idx >= MAX_INNINGS) idx = MAX_INNINGS - 1;
    s->lineRuns[t][idx] += (uint8_t)n;
    s->runsThisHalf += n;
    PitcherStats *p = cur_pitcher(s);
    p->r += (uint8_t)n;
    if (rbiBatterSlot >= 0 && rbiBatterSlot < LINEUP) s->bat[t][rbiBatterSlot].rbi += (uint8_t)n;
    rules_check_game_end(s);
}

void rules_next_batter(RulesState *s) {
    s->batter[s->half] = (s->batter[s->half] + 1) % LINEUP;
    s->balls = s->strikes = 0;
}

bool rules_is_walkoff_situation(const RulesState *s) {
    return s->half == 1 && s->inning >= s->maxInnings;
}

void rules_check_game_end(RulesState *s) {
    if (s->gameOver) return;
    int away = s->score[TEAM_AWAY], home = s->score[TEAM_HOME];
    // Walk-off during the bottom half of the final/extra inning
    if (s->half == 1 && s->inning >= s->maxInnings && home > away) {
        s->gameOver = true;
        s->winner = TEAM_HOME;
        return;
    }
    if (!s->halfOver) return;
    // End of a half inning
    if (s->half == 0 && s->inning >= s->maxInnings && home > away) {
        // home team leads after the top of the last inning: bottom half not needed
        s->gameOver = true;
        s->winner = TEAM_HOME;
        return;
    }
    if (s->half == 1 && s->inning >= s->maxInnings && home != away) {
        s->gameOver = true;
        s->winner = home > away ? TEAM_HOME : TEAM_AWAY;
        return;
    }
    if (s->half == 1 && s->inning >= MAX_INNINGS) {
        // safety valve: extremely long game -> declare the leader / home tie-break
        s->gameOver = true;
        s->winner = home >= away ? TEAM_HOME : TEAM_AWAY;
    }
}

void rules_next_half(RulesState *s) {
    if (s->gameOver) return;
    s->halfOver = false;
    s->outs = s->balls = s->strikes = 0;
    s->bases[0] = s->bases[1] = s->bases[2] = -1;
    s->runsThisHalf = 0;
    if (s->half == 0) {
        s->half = 1;
    } else {
        s->half = 0;
        s->inning++;
    }
}

int rules_runners_on(const RulesState *s) {
    return (s->bases[0] >= 0) + (s->bases[1] >= 0) + (s->bases[2] >= 0);
}

const char *rules_inning_label(const RulesState *s, char *buf) {
    sprintf(buf, "%s %d", s->half == 0 ? "TOP" : "BOT", s->inning);
    return buf;
}
