// RETRO DIAMOND 9 - nspire_platform.h
// Platform services: timing, paths, lifecycle. Two backends:
//  * _TINSPIRE (Ndless SDK): SP804 timer #2 at 0x900D0020 (32768 Hz), lcd_blit API
//  * host (Linux/macOS): deterministic virtual clock, used for tests & screenshots
#ifndef RD9_NSPIRE_PLATFORM_H
#define RD9_NSPIRE_PLATFORM_H

#include <stdint.h>

#define PLAT_TICK_HZ 32768u

bool plat_init(int argc, char **argv);
void plat_shutdown(void);

uint32_t plat_ticks(void);          // monotonic 32768 Hz counter (wraps every ~36 h)
bool plat_timer_ok(void);           // false if the hardware timer could not be verified
void plat_idle_until(uint32_t tick, void (*pollFn)(void));   // frame limiter (polls input while waiting)
const char *plat_data_dir(void);    // directory for save files (with trailing '/')
bool plat_is_calculator(void);
const char *plat_name(void);

// Host-only controls (no-ops on the calculator)
void plat_host_advance(uint32_t ticks);   // advance the virtual clock

#endif
