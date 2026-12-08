// RETRO DIAMOND 9 - nspire_platform.cpp
#include "nspire_platform.h"
#include <string.h>

static char s_dataDir[256] = "";

static void derive_dir(const char *path, const char *fallback) {
    strncpy(s_dataDir, fallback, sizeof(s_dataDir) - 1);
    if (!path) return;
    const char *slash = strrchr(path, '/');
    if (!slash) return;
    size_t n = (size_t)(slash - path) + 1;
    if (n >= sizeof(s_dataDir)) return;
    memcpy(s_dataDir, path, n);
    s_dataDir[n] = 0;
}

const char *plat_data_dir(void) { return s_dataDir; }

#ifdef _TINSPIRE
// ============================================================================
// TI-Nspire (Ndless) backend
// ============================================================================
#include <libndls.h>

// ARM PrimeCell SP804 dual timer at 0x900D0000 (documented in libndls/sleep.c,
// which uses timer #1 of this block for msleep() at 32 kHz). The OS tick uses
// timer #1, so we take timer #2 (offset 0x20) as a free-running 32-bit down
// counter, and restore its registers on exit.
#define SP804_T2_LOAD (*(volatile uint32_t *)0x900D0020)
#define SP804_T2_VALUE (*(volatile uint32_t *)0x900D0024)
#define SP804_T2_CTRL (*(volatile uint32_t *)0x900D0028)
#define SP804_T2_INTCLR (*(volatile uint32_t *)0x900D002C)

static uint32_t s_origLoad, s_origCtrl;
static bool s_timerOk = false;
static uint32_t s_fakeTicks = 0;

bool plat_init(int argc, char **argv) {
    derive_dir(argc > 0 ? argv[0] : 0, "/documents/");
    s_origLoad = SP804_T2_LOAD;
    s_origCtrl = SP804_T2_CTRL;
    SP804_T2_CTRL = 0;                 // disable
    SP804_T2_INTCLR = 1;
    SP804_T2_LOAD = 0xFFFFFFFFu;
    // enable(7) | free-running(6=0) | int off(5=0) | prescale 1 (3:2=00) | 32-bit(1) | wrapping(0=0)
    SP804_T2_CTRL = 0x82;
    // Verify that the counter actually moves.
    uint32_t a = SP804_T2_VALUE;
    for (volatile int i = 0; i < 400000; i++) {
    }
    uint32_t b = SP804_T2_VALUE;
    s_timerOk = (a != b);
    return true;
}

void plat_shutdown(void) {
    SP804_T2_CTRL = 0;
    SP804_T2_INTCLR = 1;
    SP804_T2_LOAD = s_origLoad;
    SP804_T2_CTRL = s_origCtrl;
}

bool plat_timer_ok(void) { return s_timerOk; }

uint32_t plat_ticks(void) {
    if (!s_timerOk) {
        // Fallback: pretend 30 FPS (each call from the frame loop advances one frame)
        return s_fakeTicks;
    }
    return ~SP804_T2_VALUE;   // down counter -> up counter
}

void plat_idle_until(uint32_t tick, void (*pollFn)(void)) {
    if (!s_timerOk) {
        s_fakeTicks += PLAT_TICK_HZ / 30;
        if (pollFn) pollFn();
        return;
    }
    for (int guard = 0; guard < 2000000; guard++) {
        if ((int32_t)(plat_ticks() - tick) >= 0) break;
        if (pollFn) pollFn();
    }
}

bool plat_is_calculator(void) { return true; }
const char *plat_name(void) { return "TI-Nspire CX II (Ndless)"; }
void plat_host_advance(uint32_t) {}

#else
// ============================================================================
// Host backend (deterministic virtual clock)
// ============================================================================
static uint32_t s_virtual = 0;

bool plat_init(int argc, char **argv) {
    derive_dir(argc > 0 ? argv[0] : 0, "./");
    strcpy(s_dataDir, "./");
    s_virtual = 0;
    return true;
}
void plat_shutdown(void) {}
bool plat_timer_ok(void) { return true; }
uint32_t plat_ticks(void) { return s_virtual; }
void plat_idle_until(uint32_t tick, void (*pollFn)(void)) {
    if ((int32_t)(s_virtual - tick) < 0) s_virtual = tick;
    if (pollFn) pollFn();
}
bool plat_is_calculator(void) { return false; }
const char *plat_name(void) { return "Host preview"; }
void plat_host_advance(uint32_t t) { s_virtual += t; }
#endif
