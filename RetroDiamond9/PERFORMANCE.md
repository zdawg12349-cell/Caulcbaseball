# RETRO DIAMOND 9: performance report

| | |
|---|---|
| **Frame rate on a real TI-Nspire CX II** | **UNTESTED.** No calculator was available. No number in this document is a frame rate measured on a calculator. |
| **What was measured** | The exact number of ARM926EJ-S instructions the calculator build executes per frame, for each scenario, at each graphics setting (§3). The minimum time those instructions need at 396 MHz is a hard lower bound (§2). |
| **How to get the real numbers** | **SETTINGS → RUN BENCHMARK** on the calculator (§1), and **SHOW FPS** during play. |

## 1. Measuring on the calculator (please fill in)

The game measures itself with the CX II's 32768 Hz hardware timer (see
DESIGN.md §1).

- **SHOW FPS** (Settings): a live frame counter, averaged over half-second
  windows.
- **RUN BENCHMARK** (Settings): plays 15 seconds of a CPU-vs-CPU game with
  the frame cap off, using the current GRAPHICS and LOW-RES settings. The
  first second is skipped as warm-up. It reports:
  - frames measured
  - average FPS
  - worst and best frame (ms)
  - average render time (ms)

  **Frame time** covers everything: input, simulation steps, rendering, the
  LCD transfer and timing overhead. **Render time** is the 3D scene plus HUD
  only. The screen header says **MEASURED ON DEVICE** on the calculator and
  **HOST BUILD** on a PC. If the timer check failed at startup, it shows
  **WARNING: TIMER NOT VERIFIED**; the numbers are then meaningless.

Run the benchmark once per row and copy the numbers here:

| GRAPHICS | LOW-RES | Average FPS | Worst frame (ms) | Avg render (ms) | OS / Ndless version |
|---|---|---|---|---|---|
| LOW | OFF | | | | |
| LOW | ON | | | | |
| MEDIUM | OFF | | | | |
| MEDIUM | ON | | | | |
| HIGH | OFF | | | | |
| HIGH | ON | | | | |

## 2. How to read the instruction counts

`tools/arm_frame_cost.sh`:
1. builds the real game code with the calculator's compiler settings
   (ARM926EJ-S, ARM mode, soft float, `-O2`);
2. runs scripted scenarios through the real `app_render()` and `app_step()`
   under `qemu-arm`;
3. counts every instruction executed inside each measured region
   (`tests/arm/frame_cost.cpp`).

**Lower bound.** The ARM926EJ-S completes **at most one instruction per
clock cycle**. So *instructions ÷ 396 MHz* is the least time a frame can
take on a CX II. The real time is longer, because of:
- multi-cycle loads, stores, multiplies and branches
- cache misses and SDRAM latency (the 150 KB color buffer and 300 KB depth
  buffer are far larger than the caches)
- the LCD transfer (`lcd_blit` copies 150 KB per frame), which is not in
  these counts

**Break-even CPI.** The useful unknown is the average **cycles per
instruction (CPI)** on the real hardware, memory stalls included. The game
holds a target frame rate as long as

> CPI × (instructions per frame) ÷ 396 MHz + LCD transfer time ≤ frame budget

At the default 30 FPS cap, each frame also runs two 60 Hz simulation steps.

| Case (MEDIUM, full resolution) | Instructions per frame incl. 2 sim steps | Lower bound | Break-even CPI for 30 FPS (33.3 ms), ignoring the LCD transfer |
|---|---|---|---|
| Batting view | 4,256,563 + 2 × 167,310 = 4,591,183 | 11.6 ms | 2.9 |
| Ball in play, play camera | 3,317,196 + 2 × 271,548 = 3,860,292 | 9.7 ms | 3.4 |
| Overview camera (HIGH, the heaviest frame) | 4,816,396 + 2 × 271,548 = 5,359,492 | 13.5 ms | 2.5 |

Whether the real CPI stays below those values is exactly what is
**untested**. The benchmark answers it. LOW graphics with LOW-RES MODE
lowers the batting view's count by 43 % (§3).

## 3. Measured instruction counts (final build)

Measured with `tools/arm_frame_cost.sh`, three frames per scenario (ten or
thirty simulation steps). "Before" is the same code before the optimizations
in §5.

| Scenario | Instructions before | Instructions now | Change | Lower bound now (ms) | Upper bound on FPS |
|---|---:|---:|---:|---:|---:|
| Menus: title screen, empty-stadium flyover (MEDIUM) | 5,017,992 | 4,330,618 | −14 % | 10.9 | 91 |
| Menus: main menu over the flyover (MEDIUM) | 5,111,042 | 4,418,468 | −14 % | 11.2 | 90 |
| Batting view, players in place (LOW) | 4,179,892 | 3,475,183 | −17 % | 8.8 | 114 |
| Batting view (MEDIUM) | 5,073,431 | 4,256,563 | −16 % | 10.7 | 93 |
| Batting view (HIGH) | 5,346,727 | 4,459,774 | −17 % | 11.3 | 89 |
| Batting view (MEDIUM, low-res) | 3,845,997 | 3,065,485 | −20 % | 7.7 | 129 |
| Batting view (LOW, low-res) | 3,052,666 | 2,422,966 | −21 % | 6.1 | 163 |
| Ball flight: pitch in flight (MEDIUM) | 5,117,475 | 4,300,793 | −16 % | 10.9 | 92 |
| Fielding: ball in play, play camera (LOW) | 2,986,773\* | 2,938,404 | −2 %\* | 7.4 | 135 |
| Fielding: ball in play (MEDIUM) | 3,650,670\* | 3,317,196 | −9 %\* | 8.4 | 119 |
| Fielding: ball in play (HIGH) | 3,828,483\* | 3,510,126 | −8 %\* | 8.9 | 113 |
| Fielding: ball in play (MEDIUM, low-res) | 3,063,497\* | 2,494,035 | −19 %\* | 6.3 | 159 |
| Full stadium: overview camera (MEDIUM) | 5,584,990 | 4,638,466 | −17 % | 11.7 | 85 |
| Full stadium: overview camera (HIGH) | 5,776,697 | 4,816,396 | −17 % | 12.2 | 82 |
| **Simulation step** during a pitch | 251,720 | 167,310 | −34 % | 0.42 | |
| **Simulation step** during live play (fielding AI, runners) | 343,118 | 271,548 | −21 % | 0.69 | |

All rows are per frame except the two simulation rows, which are per 1/60 s
step. "Upper bound on FPS" is 396 MHz ÷ instructions: render cost alone,
1 instruction per cycle, no LCD transfer. The real figure is lower.

\* **The ball-in-play rows use a different camera from their "before"
column.** The "before" numbers were taken with the old fielding camera, which
followed the ball closely. The play camera that replaced it pulls back until
the ball and every runner are in the picture, so more of the stadium is on
screen and each frame costs more. So the change in those rows mixes the
optimizations with the camera change. With the old camera, the optimizations
alone took these rows down 18–22 % (MEDIUM: 3,650,670 → 2,964,255); the
play camera then added 4–21 % (MEDIUM: 2,964,255 → 3,317,196). The live-play
simulation step also grew by about 5,000 instructions (2 %) for the camera's
framing search and the OUT/SAFE call timers.

**Scenario coverage.** These are the scenarios the specification asks for:

| Requested scenario | Rows |
|---|---|
| Empty stadium | title flyover (the stadium with no players) |
| Full stadium | overview camera: every stand, light tower, wall and the whole field in view |
| Players on screen | batting view: 9 fielders, batter, catcher and umpire |
| Batting | batting view at every setting |
| Ball flight | pitch in flight |
| Fielding | ball in play with the play camera, and the live-play simulation step |
| Menus | main menu (drawn over the 3D flyover, so not cheaper than gameplay) |

**What the settings buy** (batting view, from the table):
- MEDIUM → LOW: −18 %
- MEDIUM → HIGH: +5 %
- low-res mode: −28 % at MEDIUM, −30 % at LOW

Low-res only saves about a quarter, not three quarters, because much of the
cost is per polygon and per row (setup, edge walking, span loops), not per
pixel (§4).

### Method check

Block counting (`-d in_asm,exec,nochain`, each executed basic block weighted
by its instruction count) was checked against true single-instruction tracing
(`-one-insn-per-tb -d exec,nochain`). The check ran the same binary through
all 16 scenarios: **947,927,693** instructions in total, and **identical
counts for every scenario**. The build contains no Thumb code (0 `$t` mapping
symbols), so code bytes ÷ 4 is exact.

## 4. Where the time goes

**Render, batting view (MEDIUM).** Final build, by function, ARM
instructions over 3 frames:

| Share | Function | What it is |
|---:|---|---|
| 53 % | `rast_polygon` | edge walking, span loops, depth/flat span filling, plane setup (includes the inlined edge-slope division) |
| 11 % | `r_draw_mesh` | vertex transform, outcodes, projection (includes the inlined reciprocal) |
| 9 % | `draw_view_poly` | clipping, lighting/fog, polygon dispatch |
| 5 % | `rast_tint_rect` | translucent HUD panels |
| 4 % | `memset` | depth-buffer clear (300 KB) |
| 4 % | 32-bit divisions (`__divsi3`, `__udivsi3`) | per-polygon depth averages; the 32-bit path of `rd9_div64` |
| 3 % | `r_draw_box` | articulated player parts |
| 2 % | `mat_apply` | world-to-view vertex transform |
| 2 % | sky gradient clear | |
| ~4.5 % | soft-float arithmetic | sphere culling tests, fog |
| 1 % | text | |

**Simulation step (live play).** Dominated by soft-float arithmetic:
`__aeabi_fadd` 21 %, `__mulsf3` 16 %, `__divsf3` 13 %, comparisons ~13 %.
The float work comes from skeleton matrices (`mat_mul` 10 %), animation
sampling, and the fielding intercept search. At the 30 FPS cap, the two
steps per frame cost 7 % (pitch) to 11 % (live play) of a MEDIUM
batting-view frame.

## 5. Optimizations

**Found and done in the final pass.** Each was measured with the profiler
above. Every one except the bat fix was verified exact:
- all 25 screenshots came out **bit-identical**;
- for the skeleton change, the joint matrices themselves were compared.

1. **Exact fast 64-bit division** (`src/engine/fastdiv.h`).
   - **Problem:** libgcc's `__udivmoddi4` took **22 %** of every frame (the
     ARM926 has no divide instruction).
   - **Fix:** `rd9_div64()` returns exactly what `/` returns. It uses a
     CLZ-normalized shift-subtract loop over just the significant quotient
     bits: 8 ARM instructions per bit, in inline assembly. It handles edge
     slopes, plane gradients, clip parameters and shadow spans.
   - **Verified:** 3 million cases under qemu's ARM926 plus a unit test.
2. **Projection reciprocal.**
   - **Problem:** the per-vertex `2^46 / z` was 69 % of the remaining
     division time.
   - **Fix:** `rd9_recip46()` uses a 256-entry table built at compile time
     and two integer Newton steps, then at most one multiply-and-compare
     correction. It is exact for **all 2,147,418,112 valid inputs**, checked
     exhaustively; 99.98 % need no correction.
   - **Also:** only vertices that a polygon can use without clipping are now
     projected up front.
3. **One skeleton pass instead of two.**
   - **Problem:** each player's skeleton was computed twice per step, once to
     ground the feet and once in world space.
   - **Fix:** world joints are the first pass shifted by the root
     translation. That is exact in fixed point; 720,896 updates were
     compared with zero mismatches.
   - **Effect:** simulation steps are 22–34 % cheaper.
4. **Bat joint bug fixed** (a visual fix, not an optimization).
   - **Problem:** the joint table lists the bat before the hand that holds
     it, so the bat was built from a stale hand matrix and drawn away from
     the batter.
   - **Fix:** joints are now evaluated parents-first. A regression test
     fails on the old code. Later, the batting poses were also redone so
     both hands grip the bat (DESIGN.md §5). The counts in §3 were measured
     again after that; the batting-view rows changed by about 0.1 %. They
     were measured once more after the play camera and the new out rules
     went in (see the note under §3).
5. **HUD text without newlib's `snprintf`.** The full formatter cost
   roughly 15,000–20,000 instructions per call: about 158,000 instructions
   per frame for the HUD's handful of strings, 3 % of a frame.
   `text_format()` produces identical output for the conversions the HUD
   uses; a test compares it with `snprintf`.
6. **Translucent panels.** The per-pixel blend is inlined, with the tint
   color unpacked once.

**Built in from the start** (DESIGN.md §2–3):
- **Number formats:** 16.16 fixed point for all geometry, Q14 matrices and
  a 4096-entry sine table; no floating point in the per-pixel or per-vertex
  paths.
- **Culling:** frustum culling of whole meshes by bounding sphere, outcode
  rejection of whole polygons, back-face culling, and per-quality removal of
  meshes and polygons.
- **Clipping:** guard-band clipping, so most polygons that touch the screen
  edge need no clipping at all.
- **Ground layers:** the field's flat layers are drawn in painter's order
  without depth testing or depth writes; only structures and players use
  the depth buffer.
- **Spans:** scanline spans with 1/z depth from plane equations: 64-bit
  setup once per polygon, 32-bit inner loops. Flat spans write two pixels
  per 32-bit store, unrolled ×4.
- **Textures:** only on HIGH; lower settings use each texture's
  precomputed average color.
- **Low-res mode:** renders the 3D view into a 160×120 target, then doubles
  it.
- **Player models:** three levels of detail chosen by projected height.
- **Timing:** fixed 60 Hz simulation with at most 4 steps per frame (the
  game slows down rather than spirals); a frame cap (30 by default) that
  waits on the hardware timer while still polling keys.
- **Memory:** no heap allocation during play.

**Not done** (and why):
- **Fixed-point gameplay math.** Floats keep the physics, AI and
  calibration readable. Simulation is 7–11 % of a frame, and halving it
  would gain 4–6 %.
- **Assembly span fillers.** They come next if the benchmark shows the
  device is short of 30 FPS.

## 6. Memory

| Item | Size |
|---|---:|
| Code (`.text`) | 208,868 bytes |
| Initialized data (`.data`) | 23,056 bytes |
| Zeroed data (`.bss`: stadium meshes, vertex caches, game state) | 340,540 bytes |
| Heap, allocated once at startup: 320×240 color + depth, 160×120 color + depth | 576,000 bytes |
| **Total** | **≈ 1.1 MB** of the CX II's 64 MB |
| `RetroDiamond9.tns` on the calculator (compressed) | 151,275 bytes |
| Save files | 2 × 140 bytes |

Nothing is allocated after startup. The build fails if any static
constructor sneaks in (`make check-ctors`).

## 7. Host numbers (a PC, not the calculator)

`make timing` renders a scripted game with the host build. The milliseconds
say nothing about the calculator. The polygon and pixel counts are the same
on every platform, because the code is identical.

| GRAPHICS | LOW-RES | Polygons per frame | Pixels filled per frame | Host ms/frame |
|---|---|---:|---:|---:|
| LOW | OFF | 453 | 279,255 | 0.39 |
| LOW | ON | 422 | 69,684 | 0.26 |
| MEDIUM | OFF | 678 | 308,703 | 0.50 |
| MEDIUM | ON | 654 | 77,233 | 0.32 |
| HIGH | OFF | 720 | 308,708 | 0.50 |
| HIGH | ON | 675 | 77,238 | 0.35 |

A 320×240 screen is 76,800 pixels, so full-resolution frames fill each pixel
about 4 times. Most of that is the cheap flat ground layers.

## 8. Reproducing

```bash
make timing
```

```bash
tools/arm_frame_cost.sh
```

`tools/arm_frame_cost.sh` needs the Ndless toolchain on `PATH` and `qemu-arm`
(package `qemu-user`). It takes about 6 minutes. It prints the table in §3,
lower bounds included, and writes `build/armcost/`.

To see what each scenario actually renders, build
`tests/arm/frame_cost.cpp` for the host with `-DFRAME_COST_HOST`. It then
saves each scenario's frame to `build/armcost/sceneNN.ppm` and prints its
polygon and pixel counts.
