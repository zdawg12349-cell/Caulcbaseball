#!/bin/sh
# RETRO DIAMOND 9 - count ARM instructions per rendered frame and per sim step
#
# Builds tests/arm/frame_cost.cpp for the ARM926EJ-S (the TI-Nspire CX II CPU,
# soft float) and runs it under qemu-arm with one instruction per translation
# block and the exec log on, so every executed instruction prints one line.
# Runs with and without rendering are subtracted.
#
# The result is an INSTRUCTION COUNT, not a frame time: the calculator adds
# cache misses, SDRAM latency and LCD transfer on top. See PERFORMANCE.md.
#
# needs: Ndless toolchain (arm-none-eabi-g++) on PATH, qemu-user (qemu-arm).
# usage: tools/arm_frame_cost.sh            (takes 15-30 minutes)
set -e
cd "$(dirname "$0")/.."
OUT=build/armcost
mkdir -p $OUT
FLAGS="-mcpu=arm926ej-s -marm -O2 -fno-strict-aliasing"
arm-none-eabi-gcc $FLAGS -c tests/arm/semihost_shim.c -o $OUT/shim.o
arm-none-eabi-g++ $FLAGS -std=gnu++17 -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -Isrc \
    $(find src -name '*.cpp' ! -name main.cpp) tests/arm/frame_cost.cpp $OUT/shim.o \
    --specs=rdimon.specs -Wl,--gc-sections -o $OUT/frame_cost

count() {
    qemu-arm -cpu arm926 -one-insn-per-tb -d exec,nochain $OUT/frame_cost "$@" 2>&1 >/dev/null | grep -c '^Trace'
}

S=120; N=6; K=150
A=$(count $S 0 1 0)
C=$(count $((S + N * K)) 0 1 0)
STEP=$(( (C - A) / (N * K) ))
echo "sim step: $STEP instructions"
for cfg in "0 0" "1 0" "2 0" "1 1" "0 1"; do
    set -- $cfg
    B=$(count $S $N $1 $2 $K)
    FRAME=$(( (B - C) / N ))
    echo "render quality=$1 lowres=$2: $FRAME instructions per frame (3D + HUD)"
done
