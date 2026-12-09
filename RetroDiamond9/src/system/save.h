// RETRO DIAMOND 9 - save.h
// Settings + career statistics persisted in two alternating slots
// (rd9save_a.tns / rd9save_b.tns) next to the game. Each slot carries a
// magic, a format version, a sequence number and a CRC-32, so a write that is
// interrupted (battery pulled, crash) can never destroy the last good save:
// the loader simply picks the newest slot whose CRC verifies.
#ifndef RD9_SAVE_H
#define RD9_SAVE_H

#include <stdint.h>

#define SAVE_MAGIC 0x53394452u   // "RD9S"
#define SAVE_VERSION 1

struct Settings {
    uint8_t difficulty;     // DIFF_*
    uint8_t innings;        // 3, 5, 7, 9
    uint8_t batMode;        // BATMODE_*
    uint8_t fieldAssist;
    uint8_t autoRun;
    uint8_t quality;        // QUALITY_*
    uint8_t lowRes;         // render 160x120 and upscale
    uint8_t showFps;
    uint8_t frameCap;       // 0 = 30 fps, 1 = 60 fps, 2 = uncapped
    uint8_t lastAway, lastHome, userSide;   // team select memory; userSide 0 away,1 home,2 both,3 watch
    uint8_t derbyOuts;
    uint8_t fieldArrows;    // 0 = camera-relative fielder movement, 1 = field-relative (UP = to center field)
    uint8_t altAction;      // 1 = the 5 key also works as ENTER
    uint8_t reserved[17];   // zero in older saves -> the defaults above
};

struct CareerStats {
    uint16_t games, wins, losses;
    uint32_t runsFor, runsAgainst;
    uint16_t ab, hits, homers, rbi;
    uint16_t strikeoutsPitched, outsPitched;
    uint16_t derbyBest, derbyRounds;
    uint16_t longestHomer;          // feet
    uint16_t bestExitVelo10;        // mph * 10
    uint16_t bpSwings, bpHomers;
    uint16_t ppPitches, ppStrikes;
    uint16_t teamGames[8], teamWins[8];
    uint8_t reserved[16];
};

struct SaveData {
    uint32_t magic;
    uint16_t version;
    uint16_t size;
    uint32_t sequence;
    Settings settings;
    CareerStats stats;
    uint32_t crc;                   // CRC-32 of everything before this field
};

extern Settings g_settings;
extern CareerStats g_stats;

void settings_defaults(Settings *s);
uint32_t crc32_compute(const void *data, uint32_t len);
bool save_load(void);               // false: no valid save (defaults are used)
bool save_write(void);
const char *save_status(void);      // human-readable result of the last load/write
// For tests: validate / encode buffers without touching files
bool save_decode(const SaveData *d, Settings *s, CareerStats *c);
void save_encode(SaveData *d, uint32_t seq);

#endif
