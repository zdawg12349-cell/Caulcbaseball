// RETRO DIAMOND 9 - input.cpp
#include "input.h"
#include "nspire_platform.h"
#include <string.h>

static uint32_t s_down = 0, s_pressed = 0, s_released = 0, s_prevSampled = 0;
static uint32_t s_pressTick[BTN_COUNT];
static uint32_t s_holdStart[BTN_COUNT];
static uint32_t s_lastRepeat[BTN_COUNT];
static uint32_t s_repeatFired = 0;
static uint32_t s_hostMask = 0;
static bool s_altAction = false;

#ifdef _TINSPIRE
#include <libndls.h>

static uint32_t sample_keys(void) {
    uint32_t m = 0;
    if (isKeyPressed(KEY_NSPIRE_UP) || isKeyPressed(KEY_NSPIRE_UPRIGHT) || isKeyPressed(KEY_NSPIRE_LEFTUP)) m |= BIT(BTN_UP);
    if (isKeyPressed(KEY_NSPIRE_DOWN) || isKeyPressed(KEY_NSPIRE_RIGHTDOWN) || isKeyPressed(KEY_NSPIRE_DOWNLEFT)) m |= BIT(BTN_DOWN);
    if (isKeyPressed(KEY_NSPIRE_LEFT) || isKeyPressed(KEY_NSPIRE_LEFTUP) || isKeyPressed(KEY_NSPIRE_DOWNLEFT)) m |= BIT(BTN_LEFT);
    if (isKeyPressed(KEY_NSPIRE_RIGHT) || isKeyPressed(KEY_NSPIRE_UPRIGHT) || isKeyPressed(KEY_NSPIRE_RIGHTDOWN)) m |= BIT(BTN_RIGHT);
    if (isKeyPressed(KEY_NSPIRE_ENTER) || isKeyPressed(KEY_NSPIRE_RET) || isKeyPressed(KEY_NSPIRE_CLICK)) m |= BIT(BTN_A);
    if (isKeyPressed(KEY_NSPIRE_ESC)) m |= BIT(BTN_B);
    if (isKeyPressed(KEY_NSPIRE_1)) m |= BIT(BTN_1);
    if (isKeyPressed(KEY_NSPIRE_2)) m |= BIT(BTN_2);
    if (isKeyPressed(KEY_NSPIRE_3)) m |= BIT(BTN_3);
    if (isKeyPressed(KEY_NSPIRE_4)) m |= BIT(BTN_4);
    if (isKeyPressed(KEY_NSPIRE_5)) m |= BIT(BTN_5) | (s_altAction ? BIT(BTN_A) : 0u);
    if (isKeyPressed(KEY_NSPIRE_6)) m |= BIT(BTN_6);
    if (isKeyPressed(KEY_NSPIRE_7)) m |= BIT(BTN_7);
    if (isKeyPressed(KEY_NSPIRE_8)) m |= BIT(BTN_8);
    if (isKeyPressed(KEY_NSPIRE_9)) m |= BIT(BTN_9);
    if (isKeyPressed(KEY_NSPIRE_0)) m |= BIT(BTN_0);
    if (isKeyPressed(KEY_NSPIRE_TAB)) m |= BIT(BTN_TAB);
    if (isKeyPressed(KEY_NSPIRE_MENU)) m |= BIT(BTN_MENU);
    if (isKeyPressed(KEY_NSPIRE_CTRL)) m |= BIT(BTN_CTRL);
    if (isKeyPressed(KEY_NSPIRE_SHIFT)) m |= BIT(BTN_SHIFT);
    if (isKeyPressed(KEY_NSPIRE_DEL)) m |= BIT(BTN_DEL);
    if (isKeyPressed(KEY_NSPIRE_PLUS)) m |= BIT(BTN_PLUS);
    if (isKeyPressed(KEY_NSPIRE_MINUS)) m |= BIT(BTN_MINUS);
    return m;
}
#else
static uint32_t sample_keys(void) {
    uint32_t m = s_hostMask;
    if (s_altAction && (m & BIT(BTN_5))) m |= BIT(BTN_A);
    return m;
}
#endif

void input_init(void) {
    s_down = s_pressed = s_released = s_prevSampled = 0;
    memset(s_pressTick, 0, sizeof(s_pressTick));
    memset(s_holdStart, 0, sizeof(s_holdStart));
    memset(s_lastRepeat, 0, sizeof(s_lastRepeat));
}

void input_poll(void) {
    uint32_t now = plat_ticks();
    uint32_t m = sample_keys();
    uint32_t newDown = m & ~s_prevSampled;
    uint32_t newUp = ~m & s_prevSampled;
    for (int b = 0; b < BTN_COUNT; b++) {
        if (newDown & BIT(b)) {
            if (!(s_pressed & BIT(b))) s_pressTick[b] = now;
            s_holdStart[b] = now;
            s_lastRepeat[b] = now;
        }
    }
    s_pressed |= newDown;
    s_released |= newUp;
    s_down = m;
    s_prevSampled = m;
    // auto-repeat for held keys (menus): 300 ms delay, then every 90 ms
    for (int b = 0; b < BTN_COUNT; b++) {
        if ((m & BIT(b)) && !(newDown & BIT(b))) {
            uint32_t held = now - s_holdStart[b];
            if (held > PLAT_TICK_HZ * 3 / 10 && now - s_lastRepeat[b] > PLAT_TICK_HZ * 9 / 100) {
                s_lastRepeat[b] = now;
                s_repeatFired |= BIT(b);
            }
        }
    }
}

void input_end_step(void) {
    s_pressed = 0;
    s_released = 0;
    s_repeatFired = 0;
}

bool btn_down(int b) { return (s_down & BIT(b)) != 0; }
bool btn_pressed(int b) { return (s_pressed & BIT(b)) != 0; }
bool btn_released(int b) { return (s_released & BIT(b)) != 0; }
uint32_t btn_press_tick(int b) { return s_pressTick[b]; }
bool btn_repeat(int b) { return ((s_pressed | s_repeatFired) & BIT(b)) != 0; }
bool any_pressed(void) { return s_pressed != 0; }
void input_host_set(uint32_t mask) { s_hostMask = mask; }
void input_set_alt_action(bool on) { s_altAction = on; }
uint32_t input_mask(void) { return s_down; }
