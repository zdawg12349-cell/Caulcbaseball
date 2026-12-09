// RETRO DIAMOND 9 - rules tests (count, outs, innings, walks, scoring, game end)
#include "test_framework.h"
#include "gameplay/baseball_rules.h"

TEST(rules_initial_state) {
    RulesState s;
    rules_init(&s, 9);
    CHECK_EQ(s.inning, 1);
    CHECK_EQ(s.half, 0);
    CHECK_EQ(s.outs, 0);
    CHECK_EQ(s.balls, 0);
    CHECK_EQ(s.strikes, 0);
    CHECK_EQ(s.bases[0], -1);
    CHECK_EQ(s.bases[1], -1);
    CHECK_EQ(s.bases[2], -1);
    CHECK_EQ(s.winner, -1);
    CHECK(!s.gameOver);
    CHECK_EQ(rules_batting(&s), TEAM_AWAY);
    CHECK_EQ(rules_fielding(&s), TEAM_HOME);
}

TEST(rules_strikeout_after_three_strikes) {
    RulesState s;
    rules_init(&s, 9);
    CHECK_EQ(rules_pitch(&s, CALL_STRIKE_LOOKING), PR_CONTINUE);
    CHECK_EQ(rules_pitch(&s, CALL_STRIKE_SWINGING), PR_CONTINUE);
    CHECK_EQ(s.strikes, 2);
    CHECK_EQ(rules_pitch(&s, CALL_STRIKE_SWINGING), PR_STRIKEOUT);
    CHECK_EQ(s.outs, 1);
    CHECK_EQ(s.bat[0][0].k, 1);
    CHECK_EQ(s.bat[0][0].ab, 1);
    CHECK_EQ(s.pit[1][0].k, 1);
    CHECK_EQ(s.pit[1][0].outs, 1);
    CHECK_EQ(s.pit[1][0].pitches, 3);
}

TEST(rules_foul_with_two_strikes_is_not_strike_three) {
    RulesState s;
    rules_init(&s, 9);
    rules_pitch(&s, CALL_FOUL);
    CHECK_EQ(s.strikes, 1);
    rules_pitch(&s, CALL_FOUL);
    CHECK_EQ(s.strikes, 2);
    for (int i = 0; i < 10; i++) CHECK_EQ(rules_pitch(&s, CALL_FOUL), PR_CONTINUE);
    CHECK_EQ(s.strikes, 2);
    CHECK_EQ(s.outs, 0);
    CHECK_EQ(s.pit[1][0].pitches, 12);
}

TEST(rules_walk_after_four_balls) {
    RulesState s;
    rules_init(&s, 9);
    for (int i = 0; i < 3; i++) CHECK_EQ(rules_pitch(&s, CALL_BALL), PR_CONTINUE);
    CHECK_EQ(rules_pitch(&s, CALL_BALL), PR_WALK);
    CHECK_EQ(s.bases[0], 0);      // leadoff hitter on first
    CHECK_EQ(s.bat[0][0].bb, 1);
    CHECK_EQ(s.bat[0][0].ab, 0);  // a walk is not an at-bat
    CHECK_EQ(s.pit[1][0].bb, 1);
}

TEST(rules_walk_forces_only_forced_runners) {
    RulesState s;
    rules_init(&s, 9);
    // runner on 2nd only: a walk puts the batter on 1st, 2nd stays
    s.bases[1] = 4;
    s.batter[0] = 5;
    CHECK_EQ(rules_walk(&s), 0);
    CHECK_EQ(s.bases[0], 5);
    CHECK_EQ(s.bases[1], 4);
    CHECK_EQ(s.bases[2], -1);
    // runners on 1st and 3rd: 1st->2nd, 3rd stays
    rules_init(&s, 9);
    s.bases[0] = 1;
    s.bases[2] = 2;
    s.batter[0] = 3;
    CHECK_EQ(rules_walk(&s), 0);
    CHECK_EQ(s.bases[0], 3);
    CHECK_EQ(s.bases[1], 1);
    CHECK_EQ(s.bases[2], 2);
}

TEST(rules_bases_loaded_walk_scores_a_run) {
    RulesState s;
    rules_init(&s, 9);
    s.bases[0] = 0;
    s.bases[1] = 1;
    s.bases[2] = 2;
    s.batter[0] = 3;
    CHECK_EQ(rules_walk(&s), 1);
    CHECK_EQ(s.score[0], 1);
    CHECK_EQ(s.bat[0][2].r, 1);      // runner from third scored
    CHECK_EQ(s.bat[0][3].rbi, 1);    // RBI to the batter
    CHECK_EQ(s.bases[0], 3);
    CHECK_EQ(s.bases[1], 0);
    CHECK_EQ(s.bases[2], 1);
    CHECK_EQ(s.lineRuns[0][0], 1);
}

TEST(rules_three_outs_end_the_half) {
    RulesState s;
    rules_init(&s, 9);
    s.bases[0] = 4;
    rules_out(&s);
    rules_out(&s);
    CHECK(!s.halfOver);
    rules_out(&s);
    CHECK(s.halfOver);
    rules_out(&s);               // ignored once the half is over
    CHECK_EQ(s.outs, 3);
    rules_next_half(&s);
    CHECK_EQ(s.half, 1);
    CHECK_EQ(s.inning, 1);
    CHECK_EQ(s.outs, 0);
    CHECK_EQ(s.bases[0], -1);    // bases cleared between halves
    for (int i = 0; i < 3; i++) rules_out(&s);
    rules_next_half(&s);
    CHECK_EQ(s.half, 0);
    CHECK_EQ(s.inning, 2);
}

TEST(rules_next_batter_cycles_lineup_and_resets_count) {
    RulesState s;
    rules_init(&s, 9);
    s.balls = 2;
    s.strikes = 1;
    for (int i = 0; i < 9; i++) rules_next_batter(&s);
    CHECK_EQ(s.batter[0], 0);
    CHECK_EQ(s.balls, 0);
    CHECK_EQ(s.strikes, 0);
    rules_next_batter(&s);
    CHECK_EQ(s.batter[0], 1);
    CHECK_EQ(s.batter[1], 0);    // the other team's spot is untouched
}

static void finish_half(RulesState *s) {
    for (int i = 0; i < 3; i++) rules_out(s);
}

TEST(rules_home_leading_after_top_of_ninth_ends_game) {
    RulesState s;
    rules_init(&s, 9);
    s.inning = 9;
    s.half = 0;
    s.score[1] = 3;
    s.score[0] = 1;
    finish_half(&s);
    CHECK(s.gameOver);
    CHECK_EQ(s.winner, TEAM_HOME);
}

TEST(rules_away_leading_after_bottom_of_ninth_wins) {
    RulesState s;
    rules_init(&s, 9);
    s.inning = 9;
    s.half = 1;
    s.score[0] = 4;
    s.score[1] = 2;
    finish_half(&s);
    CHECK(s.gameOver);
    CHECK_EQ(s.winner, TEAM_AWAY);
}

TEST(rules_walkoff_ends_game_immediately) {
    RulesState s;
    rules_init(&s, 9);
    s.inning = 9;
    s.half = 1;
    s.score[0] = 2;
    s.score[1] = 2;
    CHECK(rules_is_walkoff_situation(&s));
    rules_runs(&s, 1, 4);
    CHECK(s.gameOver);
    CHECK_EQ(s.winner, TEAM_HOME);
    CHECK_EQ(s.score[1], 3);
    rules_runs(&s, 2, 4);        // nothing counts after the game is over
    CHECK_EQ(s.score[1], 3);
}

TEST(rules_tie_goes_to_extra_innings) {
    RulesState s;
    rules_init(&s, 9);
    s.inning = 9;
    s.half = 1;
    s.score[0] = 5;
    s.score[1] = 5;
    finish_half(&s);
    CHECK(!s.gameOver);
    rules_next_half(&s);
    CHECK_EQ(s.inning, 10);
    CHECK_EQ(s.half, 0);
    rules_runs(&s, 1, 0);        // away scores in the 10th
    CHECK(!s.gameOver);
    finish_half(&s);
    CHECK(!s.gameOver);          // home still bats
    rules_next_half(&s);
    finish_half(&s);
    CHECK(s.gameOver);
    CHECK_EQ(s.winner, TEAM_AWAY);
    CHECK_EQ(s.lineRuns[0][9], 1);
}

TEST(rules_runs_scored_in_early_innings_do_not_end_game) {
    RulesState s;
    rules_init(&s, 9);
    s.half = 1;
    rules_runs(&s, 7, 0);
    CHECK(!s.gameOver);
    finish_half(&s);
    CHECK(!s.gameOver);
}

TEST(rules_short_game_length) {
    RulesState s;
    rules_init(&s, 3);
    s.inning = 3;
    s.half = 1;
    s.score[0] = 1;
    s.score[1] = 0;
    finish_half(&s);
    CHECK(s.gameOver);
    CHECK_EQ(s.winner, TEAM_AWAY);
}

TEST(rules_inning_label) {
    RulesState s;
    rules_init(&s, 9);
    char buf[16];
    CHECK(rules_inning_label(&s, buf)[0] == 'T');
    s.half = 1;
    s.inning = 12;
    rules_inning_label(&s, buf);
    CHECK(buf[0] == 'B' && buf[4] == '1' && buf[5] == '2');
}
