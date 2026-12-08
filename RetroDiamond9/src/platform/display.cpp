// RETRO DIAMOND 9 - display.cpp
#include "display.h"
#include <stdio.h>
#include <string.h>

#ifdef _TINSPIRE
#include <libndls.h>

static bool s_ok = false;

bool display_init(void) {
    s_ok = lcd_init(SCR_320x240_565);
    return s_ok;
}

void display_shutdown(void) { lcd_init(SCR_TYPE_INVALID); }

void display_present(const uint16_t *frame) { lcd_blit((void *)frame, SCR_320x240_565); }

const uint16_t *display_last_frame(void) { return 0; }
bool display_save_ppm(const uint16_t *, const char *) { return false; }

#else

static uint16_t s_last[SCREEN_W * SCREEN_H];

bool display_init(void) { return true; }
void display_shutdown(void) {}
void display_present(const uint16_t *frame) { memcpy(s_last, frame, sizeof(s_last)); }
const uint16_t *display_last_frame(void) { return s_last; }

bool display_save_ppm(const uint16_t *frame, const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "P6\n%d %d\n255\n", SCREEN_W, SCREEN_H);
    static unsigned char row[SCREEN_W * 3];
    for (int y = 0; y < SCREEN_H; y++) {
        for (int x = 0; x < SCREEN_W; x++) {
            uint16_t c = frame[y * SCREEN_W + x];
            int r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
            row[x * 3 + 0] = (unsigned char)((r << 3) | (r >> 2));
            row[x * 3 + 1] = (unsigned char)((g << 2) | (g >> 4));
            row[x * 3 + 2] = (unsigned char)((b << 3) | (b >> 2));
        }
        fwrite(row, 1, sizeof(row), f);
    }
    fclose(f);
    return true;
}
#endif
