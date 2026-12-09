// RETRO DIAMOND 9 - text.h
// Bitmap text (original 5x7 and 3x5 pixel fonts) and small UI primitives
// drawn straight into the current render target.
#ifndef RD9_TEXT_H
#define RD9_TEXT_H

#include <stdint.h>

enum { FONT_SMALL = 0, FONT_NORMAL = 1 };

int text_width(const char *s, int font = FONT_NORMAL, int scale = 1);
int text_height(int font = FONT_NORMAL, int scale = 1);
void text_draw(int x, int y, const char *s, uint16_t color, int font = FONT_NORMAL, int scale = 1);
void text_shadow(int x, int y, const char *s, uint16_t color, int font = FONT_NORMAL, int scale = 1);
void text_center(int cx, int y, const char *s, uint16_t color, int font = FONT_NORMAL, int scale = 1, bool shadow = true);
void text_right(int rx, int y, const char *s, uint16_t color, int font = FONT_NORMAL, int scale = 1, bool shadow = false);
void text_printf(int x, int y, uint16_t color, int font, const char *fmt, ...);
// Small snprintf for per-frame HUD text: %d %i %u %c %s %%, the '-' and '0'
// flags, a width, and a precision for %s. Output matches snprintf for these;
// newlib's full formatter costs thousands of instructions per call.
int text_format(char *buf, int size, const char *fmt, ...);

// UI helpers
void ui_panel(int x, int y, int w, int h);                     // translucent dark panel with a border
void ui_bar(int x, int y, int w, int h, uint16_t c);            // solid bar with a lighter top line
void ui_diamond(int cx, int cy, int r, uint16_t c, bool filled);
void ui_dot(int cx, int cy, int r, uint16_t c);

// Palette
#define COL_WHITE 0xFFFF
#define COL_BLACK 0x0000
extern const uint16_t COL_GOLD, COL_NAVY, COL_SKY, COL_GRAY, COL_DARK, COL_RED, COL_GREEN, COL_ORANGE, COL_YELLOW, COL_PANEL;

#endif
