// RETRO DIAMOND 9 - hud.h
// In-game 2D overlay: scorebug, count/outs/bases, batter vs pitcher, strike
// zone, batting cursor, pitch selector + meter, fielder marker, banners,
// practice-mode readouts, inning-break line score and the FPS counter.
#ifndef RD9_HUD_H
#define RD9_HUD_H

// projScale: 2 when the 3D scene was rendered at half resolution (low-res mode)
void hud_draw_game(int projScale, int fps, bool showFps);
void hud_draw_fps(int fps);

#endif
