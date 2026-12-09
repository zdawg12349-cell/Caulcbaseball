# RETRO DIAMOND 9

A retro 3D baseball game for the **TI-Nspire CX II** graphing calculator.

![Batting view](docs/screenshots/04_batting_view.png)

**Gameplay video:** [docs/gameplay.mp4](docs/gameplay.mp4) (2 min 11 s,
recorded from the game itself with `make video`). It was recorded before the
play camera, the OUT/SAFE calls and the derby rule change described below, so
it still shows the old ball-following camera and derby outs on dropped balls.

Play full nine-inning games against the computer. You pitch, bat, field and run
the bases. Everything is drawn by a small software 3D renderer written for the
calculator's ARM CPU:
- a low-poly stadium with stands, dugouts, light towers, a scoreboard and a skyline
- articulated, animated players
- a baseball you can follow through the air

The look aims at a late-90s console baseball game. All names, teams, players,
models and art are original. Nothing comes from MLB or any licensed game.

| | |
|---|---|
| **Target** | TI-Nspire CX II (non-CAS). Should also run on CX II-T / CX II CAS, which run the same Ndless; untested there. |
| **Needs** | [Ndless](https://github.com/ndless-nspire/Ndless) installed on the calculator (see [INSTALL.md](INSTALL.md) for supported OS versions) |
| **File to transfer** | `dist/RetroDiamond9.tns` (one file, ~150 KB) |
| **Built with** | Official Ndless SDK (`nspire-g++` / GCC 14.2, `genzehn`, `make-prg`) |
| **Device frame rate** | **UNTESTED**: no calculator was available. A cycle-level timing model of the CX II estimates 42–60 FPS uncapped at MEDIUM, so the default 30 FPS cap should hold ([PERFORMANCE.md §7](PERFORMANCE.md)). The game has a built-in benchmark for the real number. |

## Contents

- [Quick start](#quick-start)
- [Game modes](#game-modes)
- [Controls](#controls)
- [How to play](#how-to-play)
- [Settings and graphics options](#settings-and-graphics-options)
- [Teams](#teams)
- [Building from source](#building-from-source)
- [Testing](#testing)
- [Known limitations](#known-limitations)
- [Project layout](#project-layout)
- [Screenshots](#screenshots)

## Quick start

1. Install Ndless on the calculator, then copy `dist/RetroDiamond9.tns` to it.
   On a Chromebook use the TI-Nspire CX II Connect web app. Step by step:
   **[INSTALL.md](INSTALL.md)**.
2. On the calculator open **My Documents**, select **RetroDiamond9** and press **enter**.
3. Press **enter** on the title screen, choose **PLAY BALL**, pick teams and press **enter** on **PLAY BALL!**.

The game saves settings and career statistics in two small files,
`rd9save_a.tns` and `rd9save_b.tns`, next to the game. They are created
automatically. You cannot open them as documents; leave them where they are.

## Game modes

| Mode | What it is |
|---|---|
| **PLAY BALL** (Exhibition) | Full game, 9 innings (or 3/5/7), extra innings on a tie. Control the home team, the away team, both (two players, one calculator) or none (watch the CPU). |
| **HOME RUN DERBY** | Pick a hitter and hit as many homers as you can before you make 3–15 outs (your choice). Every ball in play is played out by the fielders and you run it out: you're only out if a fly is caught, you're tagged, or the throw beats you to the base. Misses and fouls don't count. Your best total is saved. |
| **BATTING PRACTICE** | Endless pitches from a CPU pitcher. Every ball in play is fielded and run out like in a game. Shows exit velocity, launch angle and distance for every ball you hit. |
| **PITCHING PRACTICE** | Pick one of your pitchers and work against CPU hitters. Counts, strikeouts, walks and hits are tracked. |

The main menu also has **TEAMS** (rosters and ratings), **SETTINGS**,
**STATISTICS** (your career numbers), **CONTROLS** (the in-game key
reference) and **QUIT**.

## Controls

All controls use the calculator's keypad. Nothing needs a touchpad, mouse or computer.

| When | Key | Action |
|---|---|---|
| Menus | arrows | move / change a value (left/right) |
| | **enter** | confirm |
| | **esc** | back |
| Batting | **enter** | swing. Timing is everything: early pulls the ball, late pushes it the other way. |
| | hold **up** / **down** | try to lift the ball / hit it on the ground (timing mode) |
| | arrows | move the contact cursor (zone batting mode) |
| | hold **ctrl** | power swing: more exit velocity, smaller timing window |
| Pitching | **1** **2** **3** | fastball / curveball / changeup |
| | arrows | aim the pitch |
| | **enter** | start the windup |
| | **enter** again | stop the release meter. Inside the green zone the pitch goes where you aimed; outside it spreads. |
| Fielding | arrows | run with your fielder (camera-relative; can be changed to field-relative) |
| | **1** **2** **3** | throw to first / second / third |
| | **4** or **0** | throw home |
| | **enter** | smart throw (the game picks the best base) |
| | **menu** | switch to another fielder |
| Running | **up** | all runners try to advance |
| | **down** | runners go back to their bases |
| Anytime | **tab** | change camera: Auto → Batter → Pitcher → Overview |
| | **esc** | pause menu |

Options in Settings: **ACTION KEY** makes **5** work like **enter**, so
swinging, pitching and throwing can all be done from the number pad.
**FIELDER ARROWS** switches the arrows between camera-relative movement and
field-relative movement (up always runs toward center field).

With **FIELD ASSIST** on (the default) your fielder runs to the ball and
throws automatically when you don't press anything. You can still take over at
any moment. With **AUTO RUNNERS** on, runners decide by themselves whether to
take an extra base; **up**/**down** override them.

## How to play

**Batting.** The camera sits behind the batter. Watch the pitcher's windup and
press **enter** when the ball is about to reach the plate. The swing animation
takes a fifth of a second to reach the hitting zone, so start it slightly
early. Every swing is resolved by a contact model, not a dice roll:
- Your timing error decides whether you miss, tip a foul, pull the ball or go
  the other way.
- The pitch's height decides grounder, line drive, fly or pop-up.
- The batter's contact and power ratings scale exit velocity.

The result is launched as a real 3D trajectory with drag, bounces and fence
collisions. A feedback line (EARLY / PERFECT / LATE) tells you how you did.

**Pitching.** Choose a pitch with **1**–**3** and aim with the arrows. Press
**enter** to start the windup, then press **enter** again as the meter
crosses the green zone. Each pitch type differs:
- **Fastball:** fast with a little rise.
- **Curveball:** slow, big downward and glove-side break.
- **Changeup:** looks like a fastball but arrives later, with arm-side fade.

Pitchers tire as their pitch count rises. Speed drops and control gets worse.
Use **BULLPEN** in the pause menu to bring in a reliever.

**Fielding.** When the ball is hit, the camera pulls back far enough to keep
the ball and every runner in the picture, so you can always see who is
running and where. Runners who are too small to make out get an arrow in
their team's color above their head. The best-placed fielder is selected
automatically (marked with a ring). For fly balls, a yellow and red target
shows where the ball will land. Catch the ball, then throw with
**1**/**2**/**3**/**4** (or **enter** for the smart choice).

**Outs.** On a ball in play there are only three ways to be put out, and all
are judged from real positions:
- **Caught:** a fly caught before it bounces puts the batter out, and runners
  must tag up.
- **Thrown out (force):** a fielder picks the ball up anywhere, infield or
  outfield, and gets it to a base, carried or thrown, before a forced runner
  arrives. A *ground out* is this play at first base: the ball is hit on the
  ground, fielded and thrown to first ahead of the batter.
- **Tagged:** a fielder holding the ball touches a runner who is off base.

Everything else is safe: a ball that drops in, a throw that arrives late, a
runner who beats the tag. Each close play at a base shows **OUT!** or
**SAFE!** on the spot. In a game, three strikes is also an out, as in real
baseball.

**Winning.** After nine innings the team with more runs wins. A tie goes to
extra innings. If the home team is ahead after the top of the ninth, the
bottom half isn't played. A home team taking the lead in its last at-bat ends
the game at once (walk-off). Between half innings a line score appears. At
the end you get the final score and a full box score: AB, R, H, RBI, BB, K and
HR per batter; IP, H, R, BB, K and pitches per pitcher.

The **pause menu** (**esc**) has:
- **RESUME**
- **CAMERA**
- **BULLPEN**
- **BOX SCORE**
- **CONTROLS**
- **RESTART**
- **QUIT TO MENU**

## Settings and graphics options

Open **SETTINGS** from the main menu. Use **up**/**down** to pick a line and
**left**/**right** to change it. Settings are saved when you leave the screen.

| Setting | Values | Effect |
|---|---|---|
| DIFFICULTY | EASY / NORMAL / HARD | Changes real mechanics, see below |
| INNINGS | 3 / 5 / 7 / 9 | Exhibition game length |
| BATTING | TIMING / ZONE | TIMING: auto-aimed, timing only. ZONE: also place a contact cursor over the pitch |
| FIELD ASSIST | ON / OFF | Auto-run and auto-throw for your fielder when idle |
| AUTO RUNNERS | ON / OFF | Runners make their own advance decisions |
| FIELDER ARROWS | CAMERA / FIELD | Arrow mapping when you control a fielder |
| ACTION KEY | ENTER / ENTER + 5 | Lets **5** act as **enter** |
| **GRAPHICS** | **LOW / MEDIUM / HIGH** | LOW: plain field and stands, no skyline or trees, simpler player models from closer in. MEDIUM (default): adds the outfield mowing pattern, base cutouts, the upper-deck roof, skyline, trees and the ball's motion trail. HIGH: adds texture-mapped crowds and scoreboard, on-deck circles and the most detailed player models at every distance. |
| **LOW-RES MODE** | OFF / ON | Renders the 3D view at 160×120 and doubles it to full screen (about 4× fewer pixels to fill). Menus and HUD stay sharp. Off by default. |
| SHOW FPS | OFF / ON | Frame-rate counter in the corner |
| FRAME CAP | 30 / 60 / UNCAPPED | 30 (default) keeps frame pacing even and saves battery |
| RUN BENCHMARK | | Plays a 15-second CPU-vs-CPU game and reports measured average and worst frame times on your calculator |
| RESET STATISTICS | | Clears career statistics |

If the game feels slow on your calculator, try these steps in order:
1. Set GRAPHICS to LOW.
2. Turn LOW-RES MODE on.
3. Run the benchmark after each change to compare.

**What difficulty changes** (all real mechanics, from the table in `src/gameplay/ai.cpp`):

| | Easy | Normal | Hard |
|---|---|---|---|
| CPU fielder reaction time | 0.42 s | 0.28 s | 0.17 s |
| CPU fielder speed | 92 % | 100 % | 105 % |
| CPU fielding/throwing error rate | ×1.8 | ×1.0 | ×0.5 |
| CPU throw decision delay | 0.35 s | 0.18 s | 0.06 s |
| CPU pitcher location error | ×1.45 | ×1.0 | ×0.78 |
| CPU batter timing error | ×1.40 | ×1.0 | ×0.78 |
| CPU chases bad pitches | ×1.35 | ×1.0 | ×0.72 |
| Your swing timing window | ±115 ms | ±100 ms | ±85 ms |
| Your pitch meter speed | ×0.80 | ×1.0 | ×1.22 |
| Pitch speed as seen by you | ×0.80 (slowed) | ×0.90 | real speed |

## Teams

Eight fictional clubs. Each has its own uniform colors, motto, team style, a
nine-player lineup and three pitchers with individual ratings. Batters are rated
for contact, power, speed, eye, fielding and arm; pitchers for velocity,
control, movement and stamina. The ratings feed the actual simulation:
- **Contact** and **power** change swing error and exit velocity.
- **Eye** changes CPU swing decisions.
- **Speed** sets running and fielding speed.
- **Arm** sets throw speed and release time.
- **Fielding** affects reaction time and error rate.
- **Velocity**, **control** and **movement** set pitch speed, location spread and break.
- **Stamina** sets how fast a pitcher tires.

| | Team | Style |
|---|---|---|
| COP | Copperton Comets | power |
| BAY | Bayport Gulls | pitching |
| RED | Redwood Lumberjacks | slugging |
| NEO | Neon Valley Volts | speed |
| GRA | Granite Peak Goats | defense |
| SUN | Sunset Coast Surfers | contact |
| IRN | Iron Bay Anchors | balanced |
| PRA | Prairie City Twisters | speed and pitching |

Rosters live in `assets/teams/teams.txt` and are easy to edit (see [ASSETS.md](ASSETS.md)).

## Building from source

You don't need to build anything to play: `dist/RetroDiamond9.tns` is ready
to transfer. To rebuild it you need the Ndless SDK.
`tools/setup_ndless_sdk.sh` builds it on Debian/Ubuntu, including the Linux
environment on a Chromebook. It takes 1–3 hours, mostly compiling GCC.

```bash
tools/setup_ndless_sdk.sh ~/ndless
```

```bash
make NDLESS_SDK=~/ndless/ndless-sdk
```

| Target | Result |
|---|---|
| `make` / `make release` | `dist/RetroDiamond9.tns` (-O2). Fails if any C++ static constructor sneaks in. |
| `make debug` | `dist/RetroDiamond9-debug.tns` (-O0 -g) |
| `make test` | builds and runs the host test suite |
| `make test-arm` | the same tests compiled for the calculator's ARM926 CPU and run under `qemu-arm` (optional, slow) |
| `make host` | headless PC build used for screenshots and timing |
| `make screenshots` | replays a scripted session through the real game code and regenerates `docs/screenshots/` |
| `make video` | records `docs/gameplay.mp4` from a scripted session through the real game code (needs `ffmpeg`) |
| `make clean` | removes `build/` and the generated `.tns` files |

How the `.tns` is made:
1. `nspire-g++` compiles and links an ELF.
2. `genzehn` converts it to a compressed Zehn executable.
3. `make-prg` prepends the SDK's small `zehn_loader`, so the file also runs on
   Ndless versions without native Zehn support.

The intermediate `.zehn` file stays in `build/`. **Only
`dist/RetroDiamond9.tns` goes on the calculator.**

The host build (`make host`, `make test`) needs only `g++` and `make`.

## Testing

```bash
make test
```

The suite has 66 tests with 1,409 checks, in `tests/`:
- **Rules** (`baseball_rules_tests.cpp`): count, walks with correct force
  logic, bases-loaded walks, strikeouts, fouls with two strikes, three-out
  half changes, the lineup cycle, end-of-game logic (home leads after the top
  of the 9th, walk-offs, extra innings, short games).
- **Physics** (`physics_tests.cpp`):
  - fly-ball carry against Statcast-like references, the launch-angle optimum
  - grounders that bounce and stop, home runs over the fence
  - no ball passes through the wall
  - prediction matching the simulation (fielders depend on it), throw solving
  - pitch speed, flight time, break and location
  - the swing timing → contact → spray chain
- **Game state** (`game_state_tests.cpp`):
  - full CPU-vs-CPU games on all three difficulties finish with consistent box
    scores and no stuck plays
  - determinism, plausible season statistics, difficulty effects
  - a scripted human player who pitches, swings and fields through the real
    input layer, for one side and for both sides
  - Home Run Derby, batting and pitching practice, restart, rosters, the
    control options
  - every out in a derby and in a full CPU game happens on a caught fly, a
    tag or a fielder holding the ball on the base (checked at the exact step
    the out is recorded); misses and fouls never cost a derby out
  - during live play the camera keeps every runner on screen
- **Save** (`save_tests.cpp`): CRC-32 check value, round trip, every
  single-byte corruption detected, version/magic checks, range sanitizing,
  alternating slots, falling back to the older slot when the newest is
  corrupt, truncated files.
- **Renderer** (`renderer_tests.cpp`): clipping, color packing, polygon fill
  area, depth test, full-scene coverage at every quality level, cameras in
  awkward spots, low-res upscaling, projection, text. It also checks:
  - the fast division routines give exactly the C operator's results
  - the HUD formatter matches `snprintf`
  - the bat stays in the batter's hands wherever the batter stands
  - both hands stay on the handle through the stance, swing and check
    swing, for right- and left-handed batters

`make test-arm` runs the same tests as ARM926 soft-float code under qemu. It
catches CPU-specific problems such as `char` signedness, alignment and
float-emulation differences, and it runs the ARM assembly path of the
division routine. With the final code, all 66 tests and 1,409 checks pass
there too.

The simulated statistics differ slightly between the two builds (3.94 vs
3.88 runs per team in the statistics test). Float rounding differs between
a PC's FPU and the calculator's soft-float library. Each build is
deterministic on its own.

**Testing on the calculator:** play an exhibition game, then run
**SETTINGS → RUN BENCHMARK** at each graphics level and note the numbers
(see [PERFORMANCE.md](PERFORMANCE.md)).

## Known limitations

- **Device frame rate is UNTESTED.** No TI-Nspire CX II was available. The
  code was built with the official SDK, the tests pass on the host, and they
  passed again as ARM926 code under qemu, but it has not run on real hardware.
  [PERFORMANCE.md](PERFORMANCE.md) gives measured instruction counts, the
  hard upper bounds they imply, and an estimate from a timing model of the
  CX II's CPU, caches and memory (`tools/cx2_frame_estimate.sh`). Use the
  in-game benchmark for real numbers.
- **Ndless is required**, and Ndless supports only specific OS versions
  ([INSTALL.md](INSTALL.md)). TI's newer OS releases may not be supported yet.
- **Timer:** the game uses the second channel of the SP804 timer at
  `0x900D0020` for frame timing (libndls uses the first channel of the same
  block for `msleep`). It checks at startup that the timer counts. If not, it
  falls back to a fixed 30 FPS pace and the benchmark shows a warning.
- **No sound.** The CX II has no speaker.
- Not implemented: stolen bases, pickoffs, bunts, hit-by-pitch, balks, the
  infield fly rule, dropped third strikes, pinch hitters and defensive
  substitutions. Only pitchers can be changed (3 per team). The pitcher bats
  ninth (no designated hitter).
- Compared with MLB, simulated games differ in a few ways:
  - low pitch counts: about 170 per game for both teams together, against
    roughly 290 in MLB, because there are few foul balls and few deep counts
  - about half as many walks
  - slightly fewer runs and fewer double plays
- The two save files show up in My Documents as documents that can't be
  opened. That is how Ndless programs store data.
- Two-player mode (YOU CONTROL: BOTH TEAMS) shares one keypad. Players take
  turns, the batting side and the fielding side swapping each half inning.

## Project layout

```
README.md  INSTALL.md  PERFORMANCE.md  DESIGN.md  ASSETS.md  Makefile
src/
  main.cpp                 fixed-timestep loop, frame cap, FPS measurement, host tools
  platform/                Ndless/host backends: timer, keypad, LCD
  engine/                  fixed-point math, exact fast division, camera,
                           3D pipeline, rasterizer
  entities/                stadium, players (articulated models), baseball
  animation/               keyframe clips, blending, procedural run cycle
  gameplay/                rules, game flow, pitching, batting, physics,
                           fielding, baserunning, AI, teams
  interface/               menus, HUD, scoreboard, text, 3D scene assembly
  system/                  save files, RNG
  generated/               C headers produced by tools/asset_converter.py
assets/                    editable source data: teams, fonts, animations, model
tests/                     host test suite (+ tests/arm: qemu helpers)
tools/                     asset converter, SDK setup, screenshot/PPM tools,
                           ARM instruction counter (arm_frame_cost.sh)
docs/screenshots/          images generated by `make screenshots`
docs/gameplay.mp4          gameplay video generated by `make video`
dist/RetroDiamond9.tns     the calculator executable
```

Architecture, rendering and gameplay details: [DESIGN.md](DESIGN.md).

## Screenshots

Every image below is a real frame from the game. The host build replays
scripted key presses through the same game code and saves the 320×240
framebuffer (`make screenshots`). Images are shown at 2× size.

| | | |
|---|---|---|
| ![](docs/screenshots/01_title.png) Title | ![](docs/screenshots/02_main_menu.png) Main menu | ![](docs/screenshots/03_team_select.png) Team select |
| ![](docs/screenshots/05_pitch_incoming.png) Pitch on the way | ![](docs/screenshots/06_ball_in_play.png) Ball in play | ![](docs/screenshots/07_play_result.png) Play result |
| ![](docs/screenshots/08_overview_camera.png) Overview camera | ![](docs/screenshots/09_pause_menu.png) Pause menu | ![](docs/screenshots/10_box_score.png) Box score |
| ![](docs/screenshots/17_pitching_aim.png) Aiming a curveball | ![](docs/screenshots/18_pitch_meter.png) Release meter | ![](docs/screenshots/16_derby_swing.png) Home Run Derby |
| ![](docs/screenshots/11_low_res_mode.png) Low-res mode | ![](docs/screenshots/12_teams.png) Teams | ![](docs/screenshots/13_settings.png) Settings |
| ![](docs/screenshots/20_game_over.png) Game over | ![](docs/screenshots/21_final_score.png) Final score | ![](docs/screenshots/14_controls.png) Controls |
| ![](docs/screenshots/24_graphics_low.png) GRAPHICS: LOW | ![](docs/screenshots/04_batting_view.png) GRAPHICS: MEDIUM | ![](docs/screenshots/25_graphics_high.png) GRAPHICS: HIGH |
