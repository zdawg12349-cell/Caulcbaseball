// RETRO DIAMOND 9 - teams.h
// Runtime team/player access over the generated roster data (assets/teams/teams.txt).
#ifndef RD9_TEAMS_H
#define RD9_TEAMS_H

#include "../generated/team_data.h"
#include "../entities/player.h"

const TeamData *team_get(int index);
int team_count(void);
Uniform team_uniform(int teamIndex, bool home, int skin);
// Overall ratings 0..99 for menus
int team_rating_batting(int t);
int team_rating_pitching(int t);
int team_rating_defense(int t);
int team_rating_speed(int t);
int team_rating_overall(int t);
// Fielder attributes for a position (1..9) on a team (pitcher = current pitcher)
const PlayerData *team_fielder(int t, int pos, int pitcherIdx);
const PlayerData *team_batter(int t, int slot, int pitcherIdx);

#endif
