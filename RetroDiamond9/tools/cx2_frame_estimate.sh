#!/bin/sh
# RETRO DIAMOND 9 - estimated frame times on a TI-Nspire CX II (timing model)
#
# Builds tests/arm/device_frame.cpp with the calculator's compiler settings and
# runs it on tools/nspire_cycle_sim.c (Unicorn CPU emulator + an ARM926EJ-S
# pipeline, cache, write buffer and SDRAM model) for several memory presets.
# Each measured frame is the main loop's real work: 2 simulation steps,
# app_render() and the LCD transfer (Ndless lcd_blit = memcpy on a CX II).
#
# The memory presets bracket the undocumented CX II bus clock and SDRAM timings:
#   fast    AHB 198 MHz (2 CPU cycles per bus cycle): line fill 20, write 6, burst 2
#   middle  AHB 132 MHz (3 CPU cycles per bus cycle): line fill 33, write 9, burst 4
#   slow    AHB  99 MHz (4 CPU cycles per bus cycle): line fill 50, write 16, burst 8
#   slow writes     slow, and every buffered store costs 24 cycles (12 in a burst)
#   write-through   middle, with the data cache in write-through mode
#   worst           line fill 70, write 24/12 and write-through, all at once
# (cycles are 396 MHz CPU cycles)
#
# Output per scenario: render + LCD transfer + one sim step (x steps per frame)
# in ms, then the frame rate with the frame cap off. With the cap on (30 by
# default) the game runs at 30 FPS whenever that number is 30 or more. The
# main loop never renders more than one frame per 60 Hz step, so numbers above
# 60 mean 60.
#
# This is a MODEL ESTIMATE, not a measurement. See PERFORMANCE.md section 7.
# needs: Ndless toolchain on PATH, a C compiler, python3, and the Unicorn
# engine (pip install unicorn). Takes about 2 minutes on 4 cores.
set -e
cd "$(dirname "$0")/.."
OUT=${OUT:-build/devsim}
mkdir -p $OUT
FLAGS="-mcpu=arm926ej-s -marm -O2 -fno-strict-aliasing"
arm-none-eabi-gcc $FLAGS -c tests/arm/semihost_shim.c -o $OUT/shim.o
arm-none-eabi-g++ $FLAGS -std=gnu++17 -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -Isrc \
    $(find src -name '*.cpp' ! -name main.cpp) tests/arm/device_frame.cpp $OUT/shim.o \
    --specs=rdimon.specs -Wl,--gc-sections -o $OUT/device_frame
U=$(python3 -c "import unicorn, os; print(os.path.dirname(unicorn.__file__))")
cc -O2 -o $OUT/sim tools/nspire_cycle_sim.c -I$U/include $U/lib/libunicorn.so.2 -Wl,-rpath,$U/lib

run() { $OUT/sim $OUT/device_frame $2 $3 $4 $5 > $OUT/$1.txt; }
run fast 20 6 2 0 & run middle 33 9 4 0 & run slow 50 16 8 0 & wait
run slow_writes 50 24 12 0 & run write_through 33 9 4 1 & run worst 70 24 12 1 & wait

python3 - $OUT fast middle slow slow_writes write_through worst <<'EOF'
import sys
out, sets = sys.argv[1], sys.argv[2:]
HZ = 396e6
names, res = {}, {}
for f in sets:
    r = {}
    for l in open(f"{out}/{f}.txt"):
        if l.startswith("scenario "):
            i, n = l[9:].strip().split("|", 1)
            names[int(i)] = n
        elif l.startswith("result "):
            p = l[7:].split("|")
            fr = int(p[1])
            r[int(p[0])] = [int(x) / fr for x in p[2:5]]
    res[f] = r
print("estimated TI-Nspire CX II frame (ms: render + LCD + sim step x steps) and FPS with the cap off")
print()
print(f"{'scenario':46s}" + "".join(f"{f:>15s}" for f in sets))
for s in sorted(names):
    line = f"{names[s][:46]:46s}"
    for f in sets:
        step, ren, lcd = res[f][s]
        s1 = step / 2 / HZ
        t = (ren + lcd) / HZ / (1 - 60 * s1)   # steps per frame = 60 * frame time
        line += f"{min(60.0, 1 / t):15.1f}"
    print(line)
print()
f = "middle"
print(f"breakdown, {f} preset:")
for s in sorted(names):
    step, ren, lcd = res[f][s]
    s1 = step / 2 / HZ
    t = (ren + lcd) / HZ / (1 - 60 * s1)
    print(f"  {names[s][:46]:46s} render {ren / HZ * 1e3:5.1f}  lcd {lcd / HZ * 1e3:4.1f}  step {s1 * 1e3:4.2f} x {60 * t:3.1f}  = {t * 1e3:5.1f} ms")
EOF
