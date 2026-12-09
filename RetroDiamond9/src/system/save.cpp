// RETRO DIAMOND 9 - save.cpp
#include "save.h"
#include "../platform/nspire_platform.h"
#include <stdio.h>
#include <string.h>

Settings g_settings;
CareerStats g_stats;
static uint32_t s_seq = 0;
static int s_nextSlot = 0;
static char s_status[48] = "NOT LOADED";

void settings_defaults(Settings *s) {
    memset(s, 0, sizeof(*s));
    s->difficulty = 1;
    s->innings = 9;
    s->batMode = 0;
    s->fieldAssist = 1;
    s->autoRun = 1;
    s->quality = 1;
    s->lowRes = 0;
    s->showFps = 0;
    s->frameCap = 0;
    s->lastAway = 0;
    s->lastHome = 1;
    s->userSide = 1;
    s->derbyOuts = 10;
}

uint32_t crc32_compute(const void *data, uint32_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    while (len--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static void sanitize(Settings *s) {
    Settings d;
    settings_defaults(&d);
    if (s->difficulty > 2) s->difficulty = d.difficulty;
    if (s->innings != 3 && s->innings != 5 && s->innings != 7 && s->innings != 9) s->innings = 9;
    if (s->batMode > 1) s->batMode = 0;
    if (s->fieldAssist > 1) s->fieldAssist = 1;
    if (s->autoRun > 1) s->autoRun = 1;
    if (s->quality > 2) s->quality = 1;
    if (s->lowRes > 1) s->lowRes = 0;
    if (s->showFps > 1) s->showFps = 0;
    if (s->frameCap > 2) s->frameCap = 0;
    if (s->lastAway > 7) s->lastAway = 0;
    if (s->lastHome > 7) s->lastHome = 1;
    if (s->userSide > 3) s->userSide = 1;
    if (s->derbyOuts < 3 || s->derbyOuts > 20) s->derbyOuts = 10;
    if (s->fieldArrows > 1) s->fieldArrows = 0;
    if (s->altAction > 1) s->altAction = 0;
}

void save_encode(SaveData *d, uint32_t seq) {
    memset(d, 0, sizeof(*d));
    d->magic = SAVE_MAGIC;
    d->version = SAVE_VERSION;
    d->size = (uint16_t)sizeof(SaveData);
    d->sequence = seq;
    d->settings = g_settings;
    d->stats = g_stats;
    d->crc = crc32_compute(d, (uint32_t)((const uint8_t *)&d->crc - (const uint8_t *)d));
}

bool save_decode(const SaveData *d, Settings *s, CareerStats *c) {
    if (d->magic != SAVE_MAGIC) return false;
    if (d->version != SAVE_VERSION || d->size != sizeof(SaveData)) return false;   // future: migrate older versions here
    uint32_t crc = crc32_compute(d, (uint32_t)((const uint8_t *)&d->crc - (const uint8_t *)d));
    if (crc != d->crc) return false;
    *s = d->settings;
    *c = d->stats;
    sanitize(s);
    return true;
}

static void slot_path(char *buf, int slot) {
    snprintf(buf, 160, "%srd9save_%c.tns", plat_data_dir(), slot ? 'b' : 'a');
}

static bool read_slot(int slot, SaveData *d) {
    char path[160];
    slot_path(path, slot);
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t n = fread(d, 1, sizeof(*d), f);
    fclose(f);
    return n == sizeof(*d);
}

bool save_load(void) {
    settings_defaults(&g_settings);
    memset(&g_stats, 0, sizeof(g_stats));
    SaveData d[2];
    Settings st[2];
    CareerStats cs[2];
    bool ok[2];
    for (int i = 0; i < 2; i++) ok[i] = read_slot(i, &d[i]) && save_decode(&d[i], &st[i], &cs[i]);
    int best = -1;
    if (ok[0] && ok[1]) best = (int32_t)(d[1].sequence - d[0].sequence) > 0 ? 1 : 0;
    else if (ok[0]) best = 0;
    else if (ok[1]) best = 1;
    if (best < 0) {
        snprintf(s_status, sizeof(s_status), "NO SAVE - DEFAULTS");
        s_seq = 0;
        s_nextSlot = 0;
        return false;
    }
    g_settings = st[best];
    g_stats = cs[best];
    s_seq = d[best].sequence;
    s_nextSlot = 1 - best;
    snprintf(s_status, sizeof(s_status), "LOADED SLOT %c", best ? 'B' : 'A');
    return true;
}

bool save_write(void) {
    SaveData d;
    save_encode(&d, s_seq + 1);
    char path[160];
    slot_path(path, s_nextSlot);
    FILE *f = fopen(path, "wb");
    if (!f) {
        snprintf(s_status, sizeof(s_status), "SAVE FAILED (OPEN)");
        return false;
    }
    size_t n = fwrite(&d, 1, sizeof(d), f);
    int cl = fclose(f);
    if (n != sizeof(d) || cl != 0) {
        snprintf(s_status, sizeof(s_status), "SAVE FAILED (WRITE)");
        return false;
    }
    // verify by reading back
    SaveData v;
    Settings s;
    CareerStats c;
    if (!read_slot(s_nextSlot, &v) || !save_decode(&v, &s, &c)) {
        snprintf(s_status, sizeof(s_status), "SAVE FAILED (VERIFY)");
        return false;
    }
    s_seq++;
    snprintf(s_status, sizeof(s_status), "SAVED SLOT %c", s_nextSlot ? 'B' : 'A');
    s_nextSlot = 1 - s_nextSlot;
    return true;
}

const char *save_status(void) { return s_status; }
