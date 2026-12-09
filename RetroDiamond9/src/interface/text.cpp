// RETRO DIAMOND 9 - text.cpp
#include "text.h"
#include "../engine/rasterizer.h"
#include "../generated/font_data.h"
#include <stdarg.h>
#include <stdio.h>

#define C565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

const uint16_t COL_GOLD = C565(250, 196, 40);
const uint16_t COL_NAVY = C565(14, 26, 58);
const uint16_t COL_SKY = C565(120, 180, 240);
const uint16_t COL_GRAY = C565(150, 156, 168);
const uint16_t COL_DARK = C565(30, 34, 46);
const uint16_t COL_RED = C565(230, 50, 50);
const uint16_t COL_GREEN = C565(60, 210, 90);
const uint16_t COL_ORANGE = C565(250, 128, 32);
const uint16_t COL_YELLOW = C565(255, 236, 80);
const uint16_t COL_PANEL = C565(16, 22, 40);

static inline void put(int x, int y, uint16_t c) {
    const RenderTarget *t = rast_target();
    if ((unsigned)x < (unsigned)t->w && (unsigned)y < (unsigned)t->h) t->color[y * t->w + x] = c;
}

static void glyph(int x, int y, unsigned char ch, uint16_t color, int font, int scale) {
    if (ch >= 'a' && ch <= 'z') ch = (unsigned char)(ch - 32);
    if (ch < 32 || ch > 127) ch = '?';
    int gi = ch - 32;
    int gw = font == FONT_SMALL ? 3 : 5, gh = font == FONT_SMALL ? 5 : 7;
    for (int row = 0; row < gh; row++) {
        uint8_t bits = font == FONT_SMALL ? kFont3x5[gi][row] : kFont5x7[gi][row];
        if (!bits) continue;
        for (int col = 0; col < gw; col++) {
            if (!(bits & (1 << (gw - 1 - col)))) continue;
            if (scale == 1) {
                put(x + col, y + row, color);
            } else {
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++) put(x + col * scale + sx, y + row * scale + sy, color);
            }
        }
    }
}

int text_width(const char *s, int font, int scale) {
    int adv = (font == FONT_SMALL ? 4 : 6) * scale;
    int n = 0;
    while (s[n]) n++;
    return n ? n * adv - scale : 0;
}

int text_height(int font, int scale) { return (font == FONT_SMALL ? 5 : 7) * scale; }

void text_draw(int x, int y, const char *s, uint16_t color, int font, int scale) {
    int adv = (font == FONT_SMALL ? 4 : 6) * scale;
    for (; *s; s++, x += adv)
        if (*s != ' ') glyph(x, y, (unsigned char)*s, color, font, scale);
}

void text_shadow(int x, int y, const char *s, uint16_t color, int font, int scale) {
    text_draw(x + 1, y + 1, s, COL_BLACK, font, scale);
    text_draw(x, y, s, color, font, scale);
}

void text_center(int cx, int y, const char *s, uint16_t color, int font, int scale, bool shadow) {
    int x = cx - text_width(s, font, scale) / 2;
    if (shadow) text_shadow(x, y, s, color, font, scale);
    else text_draw(x, y, s, color, font, scale);
}

void text_right(int rx, int y, const char *s, uint16_t color, int font, int scale, bool shadow) {
    int x = rx - text_width(s, font, scale);
    if (shadow) text_shadow(x, y, s, color, font, scale);
    else text_draw(x, y, s, color, font, scale);
}

int text_format(char *buf, int size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = 0;   // characters produced (written while they fit)
    auto put = [&](char c) {
        if (n < size - 1) buf[n] = c;
        n++;
    };
    while (*fmt) {
        char c = *fmt++;
        if (c != '%') { put(c); continue; }
        bool left = false, zero = false;
        for (;; fmt++) {
            if (*fmt == '-') left = true;
            else if (*fmt == '0') zero = true;
            else break;
        }
        int width = 0, prec = -1;
        while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            while (*fmt >= '0' && *fmt <= '9') prec = prec * 10 + (*fmt++ - '0');
        }
        char conv = *fmt ? *fmt++ : 0;
        char tmp[12];
        const char *str = tmp;
        int len = 0;
        bool neg = false;
        if (conv == 'd' || conv == 'i' || conv == 'u') {
            unsigned v;
            if (conv == 'u') v = va_arg(ap, unsigned);
            else {
                int sv = va_arg(ap, int);
                neg = sv < 0;
                v = neg ? 0u - (unsigned)sv : (unsigned)sv;
            }
            char rev[12];
            int k = 0;
            do { rev[k++] = (char)('0' + v % 10); v /= 10; } while (v);
            while (k) tmp[len++] = rev[--k];
        } else if (conv == 'c') {
            tmp[len++] = (char)va_arg(ap, int);
        } else if (conv == 's') {
            str = va_arg(ap, const char *);
            if (!str) str = "(null)";
            while (str[len] && (prec < 0 || len < prec)) len++;
        } else if (conv == '%') {
            tmp[len++] = '%';
        } else {
            continue;   // unsupported conversion: dropped
        }
        int body = len + (neg ? 1 : 0);
        int pad = width > body ? width - body : 0;
        bool zpad = zero && !left && conv != 's' && conv != 'c' && conv != '%';
        if (!left && !zpad) for (int i = 0; i < pad; i++) put(' ');
        if (neg) put('-');
        if (zpad) for (int i = 0; i < pad; i++) put('0');
        for (int i = 0; i < len; i++) put(str[i]);
        if (left) for (int i = 0; i < pad; i++) put(' ');
    }
    if (size > 0) buf[n < size ? n : size - 1] = 0;
    va_end(ap);
    return n;
}

void text_printf(int x, int y, uint16_t color, int font, const char *fmt, ...) {
    char buf[96];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    text_draw(x, y, buf, color, font, 1);
}

void ui_panel(int x, int y, int w, int h) {
    rast_tint_rect(x, y, w, h, COL_PANEL, 190);
    rast_rect(x, y, w, h, rgb565(70, 84, 120));
}

void ui_bar(int x, int y, int w, int h, uint16_t c) {
    rast_fill_rect(x, y, w, h, c);
    rast_hline(x, y, w, rgb565_scale(c, 330));
}

void ui_diamond(int cx, int cy, int r, uint16_t c, bool filled) {
    if (filled) {
        for (int dy = -r; dy <= r; dy++) {
            int hw = r - (dy < 0 ? -dy : dy);
            rast_hline(cx - hw, cy + dy, hw * 2 + 1, c);
        }
    } else {
        rast_line(cx, cy - r, cx + r, cy, c);
        rast_line(cx + r, cy, cx, cy + r, c);
        rast_line(cx, cy + r, cx - r, cy, c);
        rast_line(cx - r, cy, cx, cy - r, c);
    }
}

void ui_dot(int cx, int cy, int r, uint16_t c) { rast_disc(cx, cy, r, c); }
