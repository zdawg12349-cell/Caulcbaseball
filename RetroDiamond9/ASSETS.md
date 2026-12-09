# RETRO DIAMOND 9: assets

All content in this game is **original**: the code, models, animations,
fonts, team names and identities, player names, the stadium and the
textures. Nothing is taken from MLB, MLB The Show or any other game: no
logos, team or player names, likenesses, art, fonts, music or sounds. "MLB
The Show-inspired" refers only to the presentation style: camera angles, a
scorebug HUD, and the pitch selector and meter.

The game has **no sound**. The spec makes audio optional, and the TI-Nspire
CX II has no speaker.

## How assets reach the calculator

The calculator build loads no files except the save file. Every asset is a
human-editable text file in `assets/`. `tools/asset_converter.py` compiles
the files into C headers in `src/generated/`, which are committed so a build
doesn't need Python.

```bash
python3 tools/asset_converter.py           # regenerate src/generated/*.h
python3 tools/asset_converter.py --check   # verify the headers are up to date (exit 1 if not)
```

The converter validates as it goes:
- glyph sizes
- key order, and joint and clip names
- clip order against the game's enum
- positions, ratings (1–99), handedness, skin tones (0–3) and required colors
- roster shape (9 batters and 3 pitchers per team)

It exits with an error message naming the file (and line, where there is
one).

| Source | Generated | Used by |
|---|---|---|
| `assets/fonts/font5x7.txt` | `src/generated/font_data.h` | menus, HUD (`interface/text.cpp`) |
| `assets/fonts/font3x5.txt` | `src/generated/font_data.h` | small labels, box score, stadium scoreboard |
| `assets/animations/clips.anim` | `src/generated/anim_data.h` | all 17 keyframe clips (`animation/animation.cpp`) |
| `assets/models/player.model` | `src/generated/model_data.h` | the articulated player (`entities/player.cpp`) |
| `assets/teams/teams.txt` | `src/generated/team_data.h` | 8 teams, 96 players (`gameplay/teams.cpp`) |

## Formats

### Fonts (`assets/fonts/*.txt`)

Each glyph is a `glyph <char>` line followed by its rows: 7 rows of 5
pixels, or 5 rows of 3. `#` is on and `.` is off. Lowercase letters use the
uppercase glyphs. A few spare ASCII codes hold icons: `^` and `` ` `` are
up and down triangles (inning arrow), `~` is a ball icon, `{` and `}` are
arrows. Both fonts were drawn for this game.

### Player model (`assets/models/player.model`)

Units are feet. The model stands on y = 0 and faces +z.

```
joint NAME PARENT ox oy oz                            offset from the parent joint
part  NAME JOINT MATERIAL LODMASK cx cy cz hx hy hz   box center and half-sizes in joint space
```

- **Skeleton:** 14 joints.
- **Parts:** 30 boxes.
- **Materials:** `jersey`, `pants`, `cap`, `accent`, `skin`, `helmet`,
  `glove`, `bat`, `shoe`, `gear`. Team colors and the player's skin tone are
  substituted at draw time.
- **LODMASK:** bit 1 = near model, bit 2 = mid, bit 4 = far.

### Animations (`assets/animations/clips.anim`)

```
clip NAME duration=SECONDS loop=0|1 [event=SECONDS] [from=CLIP]
key TIME
  JOINT pitch [yaw [roll]]     degrees relative to the parent joint
  rooty FEET                   extra root height (jumps)
```

- **Unlisted joints** keep their value from the previous key.
- **`from=`** starts a clip from another clip's first key.
- **`event=`** is the time of the one moment gameplay syncs to: the ball's
  release in PITCH, THROW and CATCHER_THROW, bat contact in BAT_SWING, the
  catch in CATCH_HIGH and FIELD_LOW, and the strike call in UMP_STRIKE.
- **Order:** clips must appear in the order of `enum AnimClip` in
  `src/animation/animation.h`; the converter checks this.
- **Feet:** the engine keeps the feet grounded automatically, so crouches
  need no root offsets.

The 17 clips: IDLE, READY, BAT_STANCE, BAT_SWING, BAT_CHECK, PITCH, THROW,
CATCH_HIGH, FIELD_LOW, CELEBRATE, CATCHER, CATCHER_THROW, UMPIRE,
UMP_STRIKE, LEADOFF, SLIDE, DEJECTED. Running and jogging are procedural,
not clips (see DESIGN.md §5).

### Teams (`assets/teams/teams.txt`)

```
team ABBR
name Name
city City
motto Text
style Label                  shown on the team card
colors jersey=#RRGGBB pants=#RRGGBB cap=#RRGGBB accent=#RRGGBB
batter POS "Name" B=R|L|S T=R|L con= pow= spd= eye= fld= arm= skin=   (9 per team, ratings 1..99)
pitcher SP|RP "Name" T=R|L vel= ctl= mov= sta= fld= arm= skin=      (3 per team)
```

The eight teams are fictional:

| Abbr | Team | Style |
|---|---|---|
| COP | Copperton Comets | power |
| BAY | Bayport Gulls | pitching |
| RED | Redwood Lumberjacks | slugging |
| NEO | Neon Valley Volts | speed |
| GRA | Granite Peak Goats | defense |
| SUN | Sunset Coast Surfers | contact |
| IRN | Iron Bay Anchors | balanced |
| PRA | Prairie City Twisters | speed + pitching |

The rosters were generated once by `tools/make_rosters.py`. That script
combines invented first and last name lists and team "styles". Its output is
an ordinary text file, so edit `teams.txt` directly and re-run the converter.
Any name matching a real person is coincidence.

## Procedural content (no image files)

Some assets are generated in code at startup, not stored as files:

- **Crowd textures:** two 32×32 RGB565 seat textures (`make_crowd()` in
  `src/entities/stadium.cpp`). Seat rows are scattered with spectators drawn
  from seeded random shirt, skin and hair colors and caps; about 18 % of
  seats are empty.
- **Scoreboard texture:** 128×32, redrawn from the live game state
  (`scoreboard.cpp`) whenever the score changes.
- **The stadium itself:** field, walls, stands, lights, skyline, trees and
  mountains, built from parametric geometry (`stadium_build()`).
- **Colors and fog:** per-polygon flat colors with precomputed lighting;
  fog blends toward the sky color.

`assets/textures/` therefore holds only a README explaining this. Low-end
quality settings don't sample textures at all: each one also stores its
average color, which is used instead.

## Screenshots

`docs/screenshots/*.png` are captured from the real game code by the host
build's scripted session (`make screenshots`). They are 2× scaled from the
320×240 framebuffer and not retouched.
