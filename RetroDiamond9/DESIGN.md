# RETRO DIAMOND 9: design notes

How the game is built and why, organized by layer. File references are
relative to `src/`.

## 1. Platform and target

**Hardware.** The TI-Nspire CX II has:
- an ARM926EJ-S CPU at 396 MHz, with **no floating-point unit**
- 64 MB of RAM
- a 320×240 16-bit color LCD

Some CX II units have a 240×320 panel mounted rotated ("HW-W").

**SDK.** Everything platform-specific uses only APIs from the official Ndless
SDK headers (`libndls`):

| Need | API | Where |
|---|---|---|
| Screen | `lcd_init(SCR_320x240_565)`, `lcd_blit(buffer, SCR_320x240_565)`, `lcd_init(SCR_TYPE_INVALID)` on exit | `platform/display.cpp` |
| Keys | `isKeyPressed(KEY_NSPIRE_*)` (arrows incl. diagonals, enter/click, esc, digits, tab, menu, ctrl, …) | `platform/input.cpp` |
| Timing | SP804 dual timer, channel 2, at `0x900D0020`, 32768 Hz free-running | `platform/nspire_platform.cpp` |
| Files | newlib `fopen`/`fread`/`fwrite` (provided by Ndless) | `system/save.cpp` |

Why these choices:
- **The new `lcd_blit` API.** It takes our RGB565 buffer and handles the
  rotated HW-W panel itself. The executable declares this with
  `genzehn --240x320-support true --uses-lcd-blit true`. No assumption is made
  about the hardware framebuffer layout.
- **Not nSDL.** The SDK bundles nSDL (SDL 1.2), but for a software renderer it
  would add a surface copy and buy nothing; `lcd_blit` is the documented
  native path.
- **The timer.** libndls's own `msleep()` (libndls/sleep.c) programs channel
  1 of the same SP804 block at 32 kHz. We take channel 2 as a free-running
  32-bit down counter and save and restore its registers. At startup we check
  that it counts; if not, the game falls back to a fixed 30 FPS pace
  (`plat_timer_ok()`), and the benchmark reports it.
- **Packaging.** `nspire-g++` builds the ELF, `genzehn` makes a compressed
  Zehn file, and `make-prg` prepends the SDK's `zehn_loader` (the SDK
  Makefile template does the same). The result is one
  `dist/RetroDiamond9.tns`.
- **No static constructors.** The game uses no C++ static constructors.
  Palette constants are `constexpr`-style macros. `make` fails if
  `.init_array`/`.ctors` would be non-empty, so the program doesn't depend on
  how a given Ndless version runs constructors.

The same code builds on a PC (`make host`). Without `_TINSPIRE` the platform
layer swaps in a virtual clock, scripted keys and a framebuffer that can be
saved as an image. Tests, screenshots and the ARM/qemu probes all run the
real game code.

## 2. Main loop (`main.cpp`)

**Fixed 60 Hz simulation.** Elapsed timer ticks (×60) accumulate. Each
time 32768 units have built up, one `app_step(1/60 s)` runs. At most 4 steps
run per frame; below 15 FPS the game slows down instead of spiralling.

**Rendering.** Rendering runs once per loop iteration, after at least one
step, so frames are never drawn without new state. A **frame cap** (30
default, 60, or uncapped) waits on the timer while polling the keypad.

**Precise swing timing.** Input is polled while the loop waits, and every key
press is stamped with the 32768 Hz tick it happened on.
`btn_press_tick()` lets the swing code back-date the swing start by the
sub-frame delay. Timing is precise even at 30 FPS.

**Measured frame times.**
- FPS is computed over half-second windows of real timer ticks.
- The benchmark records each frame's total time and render time.

**Memory.**
- **Heap:** about 0.6 MB, allocated once at startup with `malloc`:
  320×240 color (150 KB), 320×240 depth (300 KB), 160×120 color and depth
  (112 KB).
- **Static data:** about 0.35 MB (BSS) for the stadium meshes, transformed
  vertex caches and the game state.
- **No allocation during play.**
- **Total:** well under 2 MB of the CX II's 64 MB.

## 3. Renderer (`engine/`)

**Number formats.**
- Positions are 16.16 fixed point; rotation matrices are Q14.
- Trig uses a 4096-entry sine table.
- Gameplay code uses `float` (soft-float), but only for a few dozen objects
  per step, with table-based trig instead of libm.

**Pipeline per mesh (`renderer.cpp`):**
1. **Culling:** bounding-sphere test against the view frustum; whole meshes
   are skipped. Mesh/polygon `minQuality` drops detail at lower settings.
2. **Transform:** world→view with one fixed-point matrix multiply per vertex.
   Vertices are cached per mesh, so each one is transformed once.
3. **Outcodes:** polygons entirely outside one plane are dropped. Polygons
   crossing the near plane (1 ft) are clipped exactly. Side planes use a
   generous guard band, so most polygons need no side clipping; only
   oversized ones are clipped (up to 20 vertices).
4. **Projection + back-face culling** in screen space.
5. **Lighting:** flat shading. Lambert term against a fixed sun direction
   (`r_light_q14`) is precomputed into mesh colors, plus distance fog toward
   the horizon color.

**Division.** The ARM926 has no divide instruction, and libgcc's general
64-bit division costs several hundred instructions. That was about 22 % of a
frame before `engine/fastdiv.h`. The hot divisions (edge slopes, plane
gradients, clip parameters, shadow spans) now use `rd9_div64()`, a
CLZ-normalized shift-subtract loop over the significant quotient bits (an
8-instruction ARM loop). It returns exactly what `/` returns for every input.
The per-vertex `2^46 / z` of the projection has its own routine,
`rd9_recip46()`: a 256-entry table plus two Newton steps, then a
multiply-and-compare correction. It was checked against `/` for all 2^31
possible inputs. Only vertices that a polygon can use without clipping are
projected up front. A test checks both routines, and the screenshots came out
bit-identical after each change.

**Rasterizer (`rasterizer.cpp`).**
- **Spans:** polygons are walked into per-row span tables.
- **Depth:** stored as **1/z** (linear in screen space) in a 32-bit buffer,
  interpolated with plane equations set up once per polygon (64-bit setup,
  32-bit inner loops).
- **Span fillers:** flat; flat + depth; textured; textured + depth.
- **Textures:** small power-of-two (crowd strips, scoreboard), affine-mapped.
  They are used only on HIGH; on lower settings their average color is used.

**Overdraw control.** The field is drawn as **ground layers**: grass,
mowing bands, track, dirt, cutouts, lines, bases. These go in painter's order
without depth testing or writing, which is cheaper than z-buffering flat
coplanar layers. Shadows darken what is already there. Then structures and
players are drawn with the depth buffer, which resolves the stands, players
and ball correctly.

**Low-res mode** renders the 3D scene into the 160×120 target and doubles
each pixel (`rast_upscale2x`). The HUD is then drawn at full resolution.

**Quality levels (stadium and players).**
- **LOW:** base field and structures, mountains, coarse player LOD sooner.
- **MEDIUM:** adds mowing pattern, base cutouts, roof, skyline, trees.
- **HIGH:** adds textures, on-deck circles, finest player LOD.

## 4. Stadium (`entities/stadium.cpp`)

The stadium is procedural, built once at startup into static meshes. All
dimensions are in feet.

**Coordinates.** Home plate is at the origin, +z points to center field and
+x to the first-base side.

**Outfield fence.** Distance follows R(φ) = 404 − 74·(φ/45°)², so it's
330 ft down the lines and 404 ft to center.

**Parts:**
- **Field:** grass, a checkerboard mowing pattern and the warning track.
- **Infield:** dirt with the grass inset, base cutouts, the mound (a lit
  cone), batter's boxes, chalk lines, home plate and 15-inch base bags.
- **Walls and stands:**
  - a padded outfield wall with a yellow home-run line
  - bleachers in textured strips, with the batter's eye kept dark
  - side and backstop walls, and double-deck stands with a roof behind home
- **Field furniture:** foul poles, dugouts, four light towers, and a
  128×32 scoreboard texture in right-center, redrawn when the score changes.
- **Scenery:** a skyline, a ring of trees and distant mountains.

The geometry is split into chunks so frustum culling can drop whole sections.

## 5. Players and animation (`entities/player.cpp`, `animation/`)

**Model.** Each player is an **articulated** model
(`assets/models/player.model`): a 14-joint skeleton (12 of the joints are
animated) carrying 30 box parts, each rigidly attached to one joint. Parts:
pelvis, belt, torso and jersey number, head, cap/brim or batting helmet,
catcher's mask and chest pad, upper and lower arms and legs, hands, glove,
shoes, bat. Each part carries a material (jersey, pants, cap, accent, skin,
helmet), so every team's uniform colors apply. Gear (bat, glove, helmet,
catcher's gear) is switched per role. Three LODs (near, mid, far) choose
parts by projected height; the far model merges limbs into single boxes.

**Keyframe clips.** There are 17 clips (`assets/animations/clips.anim`):
- IDLE, READY (fielder crouch)
- BAT_STANCE and BAT_SWING (stance, load, stride, bat path, contact,
  follow-through, back to stance); BAT_CHECK (check swing)
- PITCH (windup, leg kick, stride, release, follow-through)
- THROW, CATCH_HIGH, FIELD_LOW (grounder pickup), CATCHER, CATCHER_THROW
- UMPIRE, UMP_STRIKE
- LEADOFF, SLIDE, CELEBRATE, DEJECTED

**Batting poses.** The arm and bat angles of every BAT_STANCE, BAT_SWING
and BAT_CHECK key were solved numerically (the solver itself is not part of
the repository) against targets: the bat knob in the right hand, the left hand on
the handle just above it, and the bat's direction. The stance holds both
hands at the back shoulder with the barrel up and back. At the contact key
the barrel crosses the plate at strike-zone height. The follow-through ends
high over the front shoulder. Extra keys after contact keep the hands
together while the angles are interpolated. A test samples all three clips
every 0.01 s, for both right- and left-handed batters. It checks that the
second hand never leaves the handle by more than 0.3 ft, plus the stance and
contact positions.

**Playback.** Clips are sampled with interpolation between keys and
cross-faded on clip changes. Clips carry **events** (pitch release, bat
contact), and gameplay syncs to them. For example, the ball leaves the
pitcher's hand at the PITCH clip's release event and follows the hand joint
until then.

**Running** is procedural: the stride frequency and arm swing follow the
player's real ground speed, so runners and fielders never slide.

**Joint matrices** are computed once per simulation step, in world space.
Joints are evaluated parents-first: the joint table follows the animation
order, in which the bat comes before the hand that holds it. One pass with the
root at the origin grounds the feet. World positions are then that result
shifted by the root translation, which is exact because translations add
exactly in fixed point. Hand and bat-tip positions come from the same
skeleton, so the ball, glove and bat line up with the animation.

## 6. Gameplay (`gameplay/`)

All gameplay runs at a fixed 60 Hz. It is **deterministic** for a given seed:
the tests replay identical games, and the AI predicts ball paths by running
the same integrator ahead of time. Determinism holds within one build. The
PC and calculator builds round floats slightly differently (hardware FPU vs
soft float), so the same seed gives slightly different games on each.

**Rules (`baseball_rules.cpp`).** Pure bookkeeping, unit-tested on its own:
- count, outs, half innings, the lineup
- walks with correct force logic
- runs, game end (including walk-offs and extra innings), the line score and
  the box score

**Game flow (`game.cpp`).**
- **Phases:** PREPITCH → WINDUP → PITCH → PITCH_END or LIVE → RESULT →
  (INNING_END) → … → GAME_OVER.
- **When a play ends:** all runners have stopped, the ball is held in the
  infield, or a dead ball has been ruled. A 25-second safety timeout is never
  hit in testing; the tests assert this.
- **Run counting:** no runs count if the third out is a force or the batter
  is out before reaching first. Otherwise only runs that crossed the plate
  before the third out count.
- **Cameras:** batting (behind and above the plate), pitching (behind the
  mound: tight on the zone while aiming, then pulled in over the pitcher's
  shoulder for the delivery), play camera, overview (high behind home) and an
  orbit between innings. All transitions are exponentially smoothed. If the
  umpire stands between the camera and the plate, the umpire isn't drawn.
- **Play camera (`game_play_camera`):** while the ball is live, it frames the
  ball (or where a dead ball landed) plus every active runner's feet and head,
  and the base a throw is going to. It looks at the middle of those points
  from behind home and searches for the closest distance at which all of them
  project inside the view with a margin: it widens by 10 % steps until they
  fit, and moves back in by 3 % when they would still fit. The distance is
  kept between frames, so the camera eases out as runners spread and back in
  as the play collapses, instead of jumping. On a home run it frames only the
  ball. A test plays a CPU game and checks that every runner is on screen in
  at least 99 % of live-play frames (the old ball-following camera managed
  22 %).
- **Derby and batting practice** play every ball out with the normal fielding
  and baserunning code, so the batter can only be put out by a catch, a force
  (holding the ball on the base first) or a tag. Misses and fouls never count
  as derby outs. The bases and the out count are cleared after each plate
  appearance, so every swing starts with the bases empty.

**Pitching (`pitching.cpp`).**
- **Flight:** each pitch flies with constant acceleration: gravity, break and
  drag. The release velocity is solved so the pitch reaches its target point
  at the plate.
  - **Fastball:** ride (+11 ft/s² lift).
  - **Curveball:** −13 ft/s² drop and glove-side sweep, scaled by the
    movement rating.
  - **Changeup:** 86 % of fastball speed (about 12–14 mph slower), with
    arm-side fade. The curveball is thrown at 81 %.
- **Location error:** a Gaussian spread. It grows with lower control, with
  fatigue (pitch count against stamina) and with the meter error (user) or
  difficulty (CPU).

**Batting (`batting.cpp`).**
- **Timing error:** the swing reaches the hitting zone 0.20 s after the
  press, compared with the moment the ball reaches the contact point
  2 ft in front of the plate.
  - Outside the timing window → whiff.
  - Near the edges → foul tip.
  - Otherwise contact.
- **Vertical miss:** comes from pitch height, the hold-up/hold-down choice
  and contact skill. It sets the launch angle (9° + 225° per foot of miss)
  and contact quality.
- **Exit velocity:** pitch speed and bat speed (power rating, power swing),
  scaled by quality.
- **Spray angle:** the timing error pulls or pushes the ball (mirrored for
  left-handed hitters).

The ball then flies through the physics. Nothing is decided by a hit/no-hit
dice roll.

**Ball physics (`ball_physics.cpp`).**
- **Flight:** gravity plus quadratic drag (calibrated to Statcast-like
  carries: about 400 ft for 100 mph at 28°).
- **Ground:** bounces with restitution, then rolling friction (different on
  grass and dirt).
- **Fences:** collision with the outfield fence (home run if it clears),
  foul-territory walls and the backstop.
- **Prediction:** a 6-second lookahead used by the fielders, and the landing
  marker.

**Fielding (`fielding.cpp`).**
- **Home spots** per position.
- **Chaser:** after contact every fielder computes the earliest point where
  it can intercept the predicted path, counting reaction time, speed and
  reach (catch height ≤ 7.4 ft). The fastest becomes the chaser, with
  hysteresis so it doesn't flip-flop.
- **Coverage:** others cover bases by rule (who covers 2nd on a ball hit up
  the middle, and so on) or back up.
- **Catching:** reach depends on height (diving extends it). Errors depend on
  the fielding rating and difficulty.
- **Throwing:** speed from arm strength, slower on long throws. Release time
  includes a crow hop on long throws. Throwing errors are possible.
- **Outs:**
  - **force:** fielder with the ball within 2.8 ft of the base before the
    runner arrives
  - **tag:** within 3.2 ft of a runner who is off base
  - **appeal:** on a runner who must retouch after a catch
  - **caught fly:** the batter is out when a fielder catches the ball before
    it bounces
  - nothing else puts a runner out on a ball in play. A test watches every
    out in a derby and a full CPU game and checks, at the step it is
    recorded, that it was one of these.
- **Calls:** each out on a ball in play, and each safe arrival at a base the
  defense is contesting (the ball is thrown there, or the ball or the fielder
  holding it is within 30 ft), adds an OUT or SAFE call at that spot for
  1.6 s. Up to four calls show at once.

**Baserunning (`baserunning.cpp`).**
- **Paths:** runners move along a 0–4 base path.
- **Force chains**, and **two outs → everyone runs**.
- **Fly balls:** runners go halfway, or tag up if the fly is deep.
- **Rounding a base:** decided as the runner approaches it, by comparing the
  defense's throw time with the runner's time plus a difficulty margin.
- **Overrides:** the user can push all runners forward or send them back.

**AI (`ai.cpp`).** One table of difficulty parameters drives everything. The
values are listed in README.md.
- **CPU pitcher:**
  - **Pitch choice:** chooses the pitch type by count.
  - **Location:** paints the corners (better on Hard), throws chase pitches
    with two strikes (48 %) and suffers the same location error model as the
    user.
- **CPU batter:** decides to swing from the perceived location, using
  eye-rating noise and the count (protects with two strikes). Its timing
  error is Gaussian (better contact means a smaller spread).
- **CPU defense:** reacts after a delay, may bobble, picks the throw with the
  best margin (receiver arrival time vs runner arrival time) or runs the ball
  in itself. On Easy it sometimes throws to the wrong base.
- **Runners:** advance by comparing times with jitter.
- **Bullpen:** CPU managers change tired pitchers.

**Calibration.** Over the test suite's batch of CPU-vs-CPU games on Normal,
the PC build averaged:
- 3.9 runs per team per game
- a .244 batting average
- 8.8 strikeouts, 1.6 walks and 1.3 home runs per team per game

The calculator build under qemu: 3.9 runs, .239, 8.7 K, 1.6 BB, 1.3 HR.
Strikeouts, home runs and batting average are close to modern MLB. Runs are
somewhat lower, and walks are about half the MLB rate.
`game_statistics_are_baseball_like` fails if these drift outside broad
ranges (runs 2–7, average .200–.320, and so on).

## 7. Interface (`interface/`)

- **`menus.cpp`:** screen state machine: title (orbiting flyover of the empty
  stadium), main menu, exhibition setup with team cards, mode setup, teams
  browser, settings, statistics, controls, pause, bullpen, box score, final
  screen, derby results, benchmark. Arrow keys auto-repeat (300 ms delay,
  then 90 ms).
- **`hud.cpp`:**
  - **Scorebug:** teams, score, inning arrow, base diamond, count, outs.
  - **Matchup bar:** batter and pitcher, pitch count, stamina bar.
  - **At the plate:** strike zone and contact cursor, pitch selector, release
    meter, pitch speed/type readout, timing feedback.
  - **Fielding:** selected-fielder ring, hints.
  - **Live play:** an arrow in the batting team's color over each runner who
    is less than 22 pixels tall on screen, and the OUT!/SAFE! calls drawn
    9 ft above the base or tag spot (kept on screen).
  - **Other:** banners (SINGLE, HOME RUN, …), mode panels, inning-break line
    score, camera label, FPS counter.
- **`scoreboard.cpp`:** line score, box score pages, and the stadium
  scoreboard texture.
- **`text.cpp`:** two original bitmap fonts (5×7, 3×5), drop shadows and
  panels. `text_format()` is a small `snprintf` for the HUD's per-frame text
  (newlib's formatter costs thousands of instructions per call); a test checks
  that its output matches `snprintf`.

## 8. Saving (`system/save.cpp`)

**Format.** A fixed `SaveData` block holds:
- magic `RD9S`, version 1, size
- a sequence number
- settings (difficulty, innings, controls options, graphics, team memory)
- career statistics: record, batting, pitching, derby best, longest homer,
  best exit velocity, practice totals, per-team games and wins
- a CRC-32

**Slots.** Writes alternate between `rd9save_a.tns` and `rd9save_b.tns`.
Each write is read back and verified. Loading picks the newest slot whose
magic, version, size and CRC all check out. Values are range-checked after
loading.

An interrupted write can therefore only damage the slot being written, never
the last good save. Missing or broken files fall back to defaults; a failed
save shows a status message and never crashes the game. Spare bytes reserved
in the settings block let new options arrive without breaking old saves.

## 9. Testing tools

- `tests/`: host unit and integration tests (see README.md → Testing).
- `tests/arm/semihost_shim.c`: lets the same tests run as bare-metal
  ARM926 code under qemu (`make test-arm`).
- `tests/arm/frame_cost.cpp` + `tools/arm_frame_cost.sh`: count executed
  ARM instructions per rendered frame and per simulation step for
  PERFORMANCE.md.
- `main.cpp --shots`: scripted screenshot session (`make screenshots`).
- `main.cpp --video`: scripted gameplay recording, written as raw frames to
  ffmpeg (`make video` → `docs/gameplay.mp4`).
- `main.cpp --timing`: host render statistics (polygons and pixels per frame
  at each setting).
