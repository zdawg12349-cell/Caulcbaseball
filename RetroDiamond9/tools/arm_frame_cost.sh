#!/bin/sh
# RETRO DIAMOND 9 - count ARM instructions per rendered frame / simulation step
#
# Builds tests/arm/frame_cost.cpp for the ARM926EJ-S (the TI-Nspire CX II CPU,
# soft float) and runs it under qemu-arm with one instruction per translation
# block and the exec log on, so every executed instruction prints one line.
# Instructions between probe_on() and probe_off() are attributed to the current
# scenario (see frame_cost.cpp).
#
# Output: instructions per frame/step, and the time those instructions need at
# 396 MHz if every instruction took exactly one cycle. The ARM926 never exceeds
# one instruction per cycle, so that time is a hard LOWER BOUND for the real
# calculator; cache misses, SDRAM latency and the LCD transfer only add to it.
# This is not a frame-rate measurement. See PERFORMANCE.md.
#
# needs: Ndless toolchain (arm-none-eabi-g++) on PATH, qemu-user (qemu-arm).
# usage: tools/arm_frame_cost.sh            (takes 10-30 minutes)
set -e
cd "$(dirname "$0")/.."
OUT=build/armcost
mkdir -p $OUT
FLAGS="-mcpu=arm926ej-s -marm -O2 -fno-strict-aliasing"
arm-none-eabi-gcc $FLAGS -c tests/arm/semihost_shim.c -o $OUT/shim.o
arm-none-eabi-g++ $FLAGS -std=gnu++17 -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -Isrc \
    $(find src -name '*.cpp' ! -name main.cpp) tests/arm/frame_cost.cpp $OUT/shim.o \
    --specs=rdimon.specs -Wl,--gc-sections -o $OUT/frame_cost

addr() { printf "%016x" "0x$(arm-none-eabi-nm $OUT/frame_cost | awk -v s="$1" '$3 == s {print $1}')"; }
ON=$(addr probe_on)
OFF=$(addr probe_off)
SC=$(addr probe_scene)

# scenario names (fast run without the log)
qemu-arm -cpu arm926 $OUT/frame_cost > $OUT/scenarios.txt
# the exec log goes to stderr: stream it through awk instead of storing it
qemu-arm -cpu arm926 -one-insn-per-tb -d exec,nochain $OUT/frame_cost 2>&1 >/dev/null |
    awk -v ON="$ON" -v OFF="$OFF" -v SC="$SC" '
    { split($4, a, "/"); pc = a[2]
      if (pc == ON) on = 1; else if (pc == OFF) on = 0; else if (pc == SC) sc++
      if (on) cnt[sc]++ }
    END { for (i = 1; i <= sc; i++) print i - 1, cnt[i] + 0 }' > $OUT/counts.txt

echo "ARM926EJ-S instruction counts (qemu-arm, soft float, -O2)"
echo "lower bound = instructions / 396 MHz (1 instruction per cycle, no stalls)"
echo
awk -F'|' 'NR == FNR { split($0, c, " "); cnt[c[1]] = c[2]; next }
    /^scenario / { split($1, s, " "); id = s[2]; per = cnt[id] / $3
        printf "%-58s %10.0f instr/%-8s >= %6.2f ms", $2, per, $4, per / 396000.0
        if ($4 == "frame") printf "  (<= %5.1f FPS)", 396000000.0 / per
        printf "\n" }
    /^done/ { print $0 }' $OUT/counts.txt $OUT/scenarios.txt
