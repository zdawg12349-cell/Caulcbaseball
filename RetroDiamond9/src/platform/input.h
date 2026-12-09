// RETRO DIAMOND 9 - input.h
// Logical buttons mapped from the TI-Nspire CX II keypad (see Controls screen).
#ifndef RD9_INPUT_H
#define RD9_INPUT_H

#include <stdint.h>

enum Button {
    BTN_UP = 0,
    BTN_DOWN,
    BTN_LEFT,
    BTN_RIGHT,
    BTN_A,          // ENTER / clickpad center: confirm, swing, throw
    BTN_B,          // ESC: pause / back
    BTN_1, BTN_2, BTN_3, BTN_4, BTN_5, BTN_6, BTN_7, BTN_8, BTN_9, BTN_0,
    BTN_TAB,        // camera
    BTN_MENU,       // in-game menu / switch fielder
    BTN_CTRL,       // modifier (e.g. power swing)
    BTN_SHIFT,
    BTN_DEL,
    BTN_PLUS,
    BTN_MINUS,
    BTN_COUNT
};

#define BIT(b) (1u << (b))

void input_init(void);
// Sample the keypad. Can be called several times per frame (the frame limiter does),
// press edges and their timestamps accumulate until input_end_step().
void input_poll(void);
void input_end_step(void);       // clears press/release edges (after the first sim step)

bool btn_down(int b);
bool btn_pressed(int b);         // went down since the last step
bool btn_released(int b);
uint32_t btn_press_tick(int b);  // platform tick of the press edge (sub-frame precision)
bool btn_repeat(int b);          // pressed, or held with auto-repeat (menus)
bool any_pressed(void);

// Host/test injection: set the full button mask for the next poll
// Control option: the 5 key also acts as ENTER (BTN_A)
void input_set_alt_action(bool on);
void input_host_set(uint32_t mask);
uint32_t input_mask(void);

#endif
