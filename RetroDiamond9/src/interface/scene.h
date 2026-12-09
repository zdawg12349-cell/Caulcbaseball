// RETRO DIAMOND 9 - scene.h
// Draws the 3D ballpark scene for a game in progress (or the menu flyover).
#ifndef RD9_SCENE_H
#define RD9_SCENE_H

#include "../engine/rasterizer.h"
#include "../engine/camera.h"

void scene_draw_game(const RenderTarget *rt);
void scene_draw_flyover(const RenderTarget *rt, float t);   // menus: orbiting camera, empty park
int scene_lod_bias(void);

#endif
