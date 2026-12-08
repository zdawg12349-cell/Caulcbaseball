// RETRO DIAMOND 9 - baseball_rules.h
// Pure rules bookkeeping (no rendering, no physics): count, outs, innings,
// base occupancy, scoring, game-ending logic and the box score.
#ifndef RD9_BASEBALL_RULES_H
#define RD9_BASEBALL_RULES_H

#include <stdint.h>

#define MAX_INNINGS 30      // extra innings supported up to this many
#define LINEUP 9

enum { TEAM_AWAY = 0, TEAM_HOME = 1 };

struct BatterStats {
    uint8_t ab, h, d2, d3, hr, rbi, bb, k, r;
};
struct PitcherStats {
    uint16_t outs;      // outs recorded (IP = outs/3)
    uint8_t h, r, bb, k, hr;
    uint16_t pitches;
};

struct RulesState {
    int inning;          // 1-based
    int half;            // 0 = top (away bats), 1 = bottom (home bats)
    int outs, balls, strikes;
    int score[2];
    int8_t bases[3];     // lineup slot occupying 1B, 2B, 3B (-1 = empty)
    int batter[2];       // current lineup slot for each team
    int maxInnings;      // regulation length (usually 9)
    uint8_t lineRuns[2][MAX_INNINGS];
    int hits[2], errors[2];
    bool gameOver;
    int winner;          // TEAM_AWAY / TEAM_HOME, -1 if not decided
    bool halfOver;       // 3 outs reached, waiting for rules_next_half()
    BatterStats bat[2][LINEUP];
    PitcherStats pit[2][3];
    int curPitcher[2];
    int runsThisHalf;
};

enum PitchResult {
    PR_CONTINUE = 0,     // at-bat continues
    PR_WALK,             // ball four (runners already forced along)
    PR_STRIKEOUT,        // strike three (out recorded)
};

enum CallType { CALL_BALL = 0, CALL_STRIKE_LOOKING, CALL_STRIKE_SWINGING, CALL_FOUL };

void rules_init(RulesState *s, int innings);
static inline int rules_batting(const RulesState *s) { return s->half; }
static inline int rules_fielding(const RulesState *s) { return 1 - s->half; }

// Apply a pitch call. Fouls with two strikes leave the count unchanged.
PitchResult rules_pitch(RulesState *s, CallType call);
// Walk: batter to first, force runners. Returns runs forced in.
int rules_walk(RulesState *s);
void rules_out(RulesState *s);                 // record one out (also pitcher stats)
void rules_runs(RulesState *s, int n, int rbiBatterSlot);   // score n runs (game-end aware)
void rules_next_batter(RulesState *s);         // resets count
void rules_next_half(RulesState *s);           // after halfOver
bool rules_is_walkoff_situation(const RulesState *s);
// Checks end-of-game conditions at the current moment (after runs or outs).
void rules_check_game_end(RulesState *s);
int rules_runners_on(const RulesState *s);
const char *rules_inning_label(const RulesState *s, char *buf);   // "TOP 5" / "BOT 9"

#endif
