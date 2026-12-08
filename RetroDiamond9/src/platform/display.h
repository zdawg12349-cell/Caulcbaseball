// RETRO DIAMOND 9 - display.h
// 320x240 RGB565 frame presentation.
//  * Calculator: lcd_init(SCR_320x240_565) + lcd_blit() (Ndless "new" LCD API, which
//    handles the CX II panel orientation/format internally).
//  * Host: keeps the last frame in memory and can write it as a PPM screenshot.
#ifndef RD9_DISPLAY_H
#define RD9_DISPLAY_H

#include <stdint.h>

#define SCREEN_W 320
#define SCREEN_H 240

bool display_init(void);
void display_shutdown(void);
void display_present(const uint16_t *frame);

// Host helpers
bool display_save_ppm(const uint16_t *frame, const char *path);
const uint16_t *display_last_frame(void);

#endif
