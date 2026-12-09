// RETRO DIAMOND 9 - save system tests (format, CRC, corruption, slot fallback)
// Runs in the build directory: writes rd9save_a.tns / rd9save_b.tns there.
#include "test_framework.h"
#include "system/save.h"
#include <stdio.h>
#include <string.h>

static void remove_saves(void) {
    remove("rd9save_a.tns");
    remove("rd9save_b.tns");
}

static long file_size(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}

static void corrupt_byte(const char *path, long offset) {
    FILE *f = fopen(path, "r+b");
    if (!f) return;
    fseek(f, offset, SEEK_SET);
    int c = fgetc(f);
    fseek(f, offset, SEEK_SET);
    fputc(c ^ 0x5A, f);
    fclose(f);
}

TEST(save_crc32_known_value) {
    // standard CRC-32 check value
    CHECK_EQ(crc32_compute("123456789", 9), 0xCBF43926u);
    CHECK_EQ(crc32_compute("", 0), 0u);
}

TEST(save_encode_decode_roundtrip) {
    settings_defaults(&g_settings);
    memset(&g_stats, 0, sizeof(g_stats));
    g_settings.difficulty = 2;
    g_settings.quality = 0;
    g_settings.lowRes = 1;
    g_stats.games = 12;
    g_stats.homers = 7;
    g_stats.runsFor = 70000;
    g_stats.teamWins[5] = 3;
    SaveData d;
    save_encode(&d, 41);
    CHECK_EQ(d.magic, SAVE_MAGIC);
    CHECK_EQ(d.version, SAVE_VERSION);
    CHECK_EQ(d.size, sizeof(SaveData));
    Settings s;
    CareerStats c;
    CHECK(save_decode(&d, &s, &c));
    CHECK_EQ(s.difficulty, 2);
    CHECK_EQ(s.quality, 0);
    CHECK_EQ(s.lowRes, 1);
    CHECK_EQ(c.games, 12);
    CHECK_EQ(c.homers, 7);
    CHECK_EQ(c.runsFor, 70000u);
    CHECK_EQ(c.teamWins[5], 3);
}

TEST(save_decode_rejects_corruption) {
    settings_defaults(&g_settings);
    memset(&g_stats, 0, sizeof(g_stats));
    SaveData d;
    save_encode(&d, 1);
    Settings s;
    CareerStats c;
    // flip each byte of the payload in turn: every single-byte corruption is caught
    uint8_t *raw = (uint8_t *)&d;
    int caught = 0, total = 0;
    for (size_t i = 0; i < sizeof(SaveData); i++) {
        raw[i] ^= 0x01;
        total++;
        if (!save_decode(&d, &s, &c)) caught++;
        raw[i] ^= 0x01;
    }
    // padding bytes (if any) are covered by the CRC too, so all must fail
    CHECK_EQ(caught, total);
    CHECK(save_decode(&d, &s, &c));
}

TEST(save_decode_rejects_wrong_version_and_magic) {
    settings_defaults(&g_settings);
    SaveData d;
    Settings s;
    CareerStats c;
    save_encode(&d, 1);
    d.version = SAVE_VERSION + 1;
    d.crc = crc32_compute(&d, (uint32_t)((uint8_t *)&d.crc - (uint8_t *)&d));
    CHECK(!save_decode(&d, &s, &c));
    save_encode(&d, 1);
    d.magic = 0x12345678u;
    d.crc = crc32_compute(&d, (uint32_t)((uint8_t *)&d.crc - (uint8_t *)&d));
    CHECK(!save_decode(&d, &s, &c));
}

TEST(save_sanitizes_out_of_range_settings) {
    settings_defaults(&g_settings);
    g_settings.difficulty = 9;
    g_settings.innings = 4;
    g_settings.quality = 7;
    g_settings.derbyOuts = 200;
    g_settings.fieldArrows = 5;
    g_settings.altAction = 9;
    SaveData d;
    save_encode(&d, 1);
    Settings s;
    CareerStats c;
    CHECK(save_decode(&d, &s, &c));
    CHECK(s.difficulty <= 2);
    CHECK(s.innings == 9);
    CHECK(s.quality <= 2);
    CHECK_RANGE(s.derbyOuts, 3, 20);
    CHECK(s.fieldArrows <= 1);
    CHECK(s.altAction <= 1);
}

TEST(save_file_roundtrip_and_alternating_slots) {
    remove_saves();
    CHECK(!save_load());                 // nothing on disk -> defaults
    CHECK_EQ(g_settings.innings, 9);
    g_stats.games = 1;
    CHECK(save_write());                 // -> slot A
    CHECK_EQ(file_size("rd9save_a.tns"), (long)sizeof(SaveData));
    g_stats.games = 2;
    CHECK(save_write());                 // -> slot B
    CHECK_EQ(file_size("rd9save_b.tns"), (long)sizeof(SaveData));
    g_stats.games = 0;
    CHECK(save_load());
    CHECK_EQ(g_stats.games, 2);          // newest wins
    g_stats.games = 3;
    CHECK(save_write());                 // overwrites the older slot (A)
    CHECK(save_load());
    CHECK_EQ(g_stats.games, 3);
}

TEST(save_corrupted_newest_slot_falls_back) {
    remove_saves();
    save_load();
    g_stats.homers = 10;
    CHECK(save_write());                 // A: seq 1
    g_stats.homers = 11;
    CHECK(save_write());                 // B: seq 2
    corrupt_byte("rd9save_b.tns", 20);   // newest becomes unreadable
    CHECK(save_load());
    CHECK_EQ(g_stats.homers, 10);        // last good save survives
    // the next write must go to the broken slot, keeping the good one intact
    g_stats.homers = 12;
    CHECK(save_write());
    CHECK(save_load());
    CHECK_EQ(g_stats.homers, 12);
    corrupt_byte("rd9save_b.tns", 30);
    CHECK(save_load());
    CHECK_EQ(g_stats.homers, 10);
}

TEST(save_truncated_file_is_ignored) {
    remove_saves();
    save_load();
    g_stats.wins = 5;
    CHECK(save_write());
    FILE *f = fopen("rd9save_a.tns", "wb");   // simulate a write cut off mid-way
    CHECK(f != 0);
    if (f) {
        fwrite("RD9S", 1, 4, f);
        fclose(f);
    }
    CHECK(!save_load());                  // only slot A existed and it is broken
    CHECK_EQ(g_stats.wins, 0);
    remove_saves();
}
