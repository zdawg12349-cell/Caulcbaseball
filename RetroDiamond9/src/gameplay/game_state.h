// RETRO DIAMOND 9 - game_state.h
// Shared state of a ball game in progress. The gameplay modules (pitching,
// batting, fielding, baserunning, AI, game flow) all operate on the single
// global `g` instance declared here. Nothing in here touches the screen, so
// whole games can be simulated headless by the host test-suite.
#ifndef RD9_GAME_STATE_H
#define RD9_GAME_STATE_H

#include "../engine/math3d.h"
#include "../engine/camera.h"
#include "../entities/player.h"
#include "../system/rng.h"
#include "ball_physics.h"
#include "baseball_rules.h"
#include "teams.h"

// ---------------------------------------------------------------- config
enum GameMode { MODE_EXHIBITION = 0, MODE_HR_DERBY, MODE_BAT_PRACTICE, MODE_PITCH_PRACTICE, MODE_COUNT };
enum Difficulty { DIFF_EASY = 0, DIFF_NORMAL, DIFF_HARD, DIFF_COUNT };
enum BatMode { BATMODE_TIMING = 0, BATMODE_ZONE };

struct GameConfig {
    int mode;
    int team[2];          // [TEAM_AWAY], [TEAM_HOME] team indices
    bool user[2];         // side controlled by the user
    int difficulty;
    int innings;          // regulation length
    int batMode;
    bool fieldAssist;     // user fielder auto-runs to the ball and auto-throws when idle
    bool autoRun;         // baserunners decide by themselves (user can still override)
    uint32_t seed;
    int derbyOuts;        // HR Derby: outs per round
    int batterSlot;       // practice/derby: lineup slot of the user's batter
    int pitcherIdx;       // pitching practice: user's pitcher (0..2)
    bool fieldArrows;     // user fielder arrows: false = camera-relative, true = field-relative (UP = to CF)
};

// ---------------------------------------------------------------- tuning per difficulty
struct DiffParams {
    float fielderReact;   // CPU fielder reaction delay (s)
    float fielderSpeed;   // CPU fielder speed multiplier
    float errorMult;      // CPU fielding/throwing error multiplier
    float cpuTimingSigma; // CPU batter timing spread multiplier
    float cpuEyeNoise;    // CPU batter perception noise (ft)
    float cpuChase;       // CPU batter chase multiplier
    float cpuControl;     // CPU pitcher location error multiplier
    float cpuPaint;       // CPU pitcher: probability of aiming at corners
    float userWindow;     // user swing contact window (s, +/-)
    float userPerfect;    // user "perfect" timing window (s, +/-)
    float userPci;        // user PCI size multiplier
    float meterSpeed;     // user pitch meter speed multiplier
    float pitchTimeScale; // pitch velocity scale while the USER bats (gives reaction time)
    float runMargin;      // CPU baserunner safety margin (s)
    float throwDelay;     // extra CPU throw decision time (s)
    float throwMistake;   // probability a CPU fielder picks a sub-optimal throw
};

// ---------------------------------------------------------------- pitches
enum PitchType { PITCH_FB = 0, PITCH_CB, PITCH_CH, PITCH_TYPES };

#define PLATE_Z 0.708f        // middle of home plate (strike zone plane)
#define CONTACT_Z 2.0f        // ideal contact point in front of the plate
#define ZONE_HALF_W 0.83f     // plate half-width + ball radius
#define ZONE_BOT 1.50f
#define ZONE_TOP 3.55f
#define CATCHER_Z (-2.6f)

struct Pitch {
    int type;
    float mph;            // release speed (display)
    Vec3f release;        // release point
    Vec3f vel0, accel;    // launch state (constant acceleration flight)
    Vec3f target;         // intended spot (z = PLATE_Z)
    Vec3f plate;          // actual crossing point at PLATE_Z
    bool strike;          // crossed through the zone
    float plateTime;      // time from release to the plate plane
    float contactTime;    // time from release to CONTACT_Z
    float catchTime;      // time from release to the catcher's mitt
    float meterErr;       // user meter accuracy (0 perfect)
};

// ---------------------------------------------------------------- swing
struct Swing {
    bool started;
    float start;          // pitch flight time when the swing began (may be negative: before release)
    bool power;
    int aim;              // TIMING mode: -1 grounder, 0 neutral, +1 lift
    bool resolved;        // contact computed
    bool contact;
    bool foulTip;
    float timingErr;      // + late, - early (s)
    float vertErr;        // ft (bat path vs ball center)
    float exitMph, launchDeg, sprayDeg, quality;
    bool checked;         // check swing (no attempt)
};

// ---------------------------------------------------------------- fielders
enum FieldTask { FT_IDLE = 0, FT_CHASE, FT_COVER, FT_BACKUP, FT_RETURN, FT_TO_BASE };
enum { POS_P = 0, POS_C, POS_1B, POS_2B, POS_3B, POS_SS, POS_LF, POS_CF, POS_RF, NUM_FIELDERS };

struct Fielder {
    PlayerEntity ent;
    const PlayerData *pd;
    Vec3f home;           // defensive alignment spot
    Vec3f target;         // where to run
    Vec3f vel;            // current ground velocity
    int task;
    int coverBase;        // 0..3 (0 = home) for FT_COVER / FT_TO_BASE
    float topSpeed;       // ft/s
    float react;          // remaining reaction delay
    float action;         // animation lock (catch/throw), s remaining
    bool hasBall;
    float holdTime;       // seconds holding the ball
    int throwBase;        // pending throw target (-1 none) during the throw animation
    float throwRelease;   // time until release during the throw animation
    bool userControlled;
};

// ---------------------------------------------------------------- runners
enum RunnerState { RS_NONE = 0, RS_ACTIVE, RS_SCORED, RS_OUT };

struct Runner {
    PlayerEntity ent;
    int slot;             // lineup slot of the batting team
    int state;
    float path;           // 0 = home, 1 = first, 2 = second, 3 = third, 4 = home (scored)
    int target;           // base running toward (integer path value)
    int startBase;        // base occupied when the pitch was thrown (0 = batter)
    int lastSafe;         // last base legally touched
    bool forced;
    bool mustRetouch;     // left early on a caught fly ball
    bool holdTag;         // waiting on the bag to tag up
    bool reachedFirst;    // batter-runner touched first
    float speed;          // ft/s
    float delay;          // start delay (batter follow-through)
    float scoreTime;      // play time when home was touched
    bool userGo;          // user override: keep advancing
    float holdAt;         // while a catchable fly is in the air, do not pass this path value (-1 none)
};
#define MAX_RUNNERS 4

// ---------------------------------------------------------------- ball state
enum BallState { BS_PITCH = 0, BS_BATTED, BS_HELD, BS_THROWN, BS_LOOSE, BS_DEAD };

// ---------------------------------------------------------------- game phases
enum Phase {
    PH_PREPITCH = 0,  // pitcher getting the sign, user picks pitch / location
    PH_WINDUP,        // delivery animation (meter for the user pitcher)
    PH_PITCH,         // ball on the way to the plate
    PH_PITCH_END,     // call displayed
    PH_LIVE,          // ball in play
    PH_RESULT,        // play over, banner
    PH_INNING_END,    // between halves (line score)
    PH_GAME_OVER,
};

enum CamMode { CAM_AUTO = 0, CAM_BATTER, CAM_PITCHER, CAM_OVERVIEW, CAM_MODES };

// Play outcome classification (for banners and the box score)
enum PlayKind {
    PK_NONE = 0, PK_SINGLE, PK_DOUBLE, PK_TRIPLE, PK_HOMER, PK_INSIDE_PARK_HR, PK_GROUND_RULE_DOUBLE,
    PK_GROUNDOUT, PK_FLYOUT, PK_LINEOUT, PK_POPOUT, PK_DOUBLE_PLAY, PK_TRIPLE_PLAY, PK_FIELDERS_CHOICE,
    PK_ERROR, PK_SAC_FLY, PK_FOUL, PK_FOUL_OUT, PK_STRIKEOUT, PK_WALK, PK_STRIKE, PK_BALL,
};

struct PracticeStats {
    int pitches, swings, contacts, hits, homers, outs;
    float longest, bestExit;
    int strikes, balls, ks, walks, hitsAllowed;   // pitching practice
    int derbyHR, derbyOuts;
    float lastExit, lastLaunch, lastDist;
    bool lastValid;
};

struct Game {
    GameConfig cfg;
    RulesState rules;
    Rng rng;
    int phase;
    float phaseTime;
    float playTime;           // time since contact (LIVE)

    // participants
    Fielder f[NUM_FIELDERS];
    Runner run[MAX_RUNNERS];  // [0] is used for the batter-runner during a play
    PlayerEntity batter;      // batter at the plate (before contact)
    PlayerEntity umpire;
    bool batterLefty;
    int pitcherHand;          // +1 right-handed, -1 left-handed (arm side sign: RHP releases at -x)

    // ball
    BallPhys ball;
    int ballState;
    int holder;               // fielder index holding the ball, -1 none
    int throwTo;              // receiving fielder for a throw in flight, -1 none
    int throwBase;            // base the throw targets
    BallPrediction pred;
    float predTimer;          // re-predict countdown
    float predAge;            // seconds since the prediction was made
    bool caughtFly;
    bool airborneSinceContact; // no ground contact since the bat
    bool fairDecided, fair;
    bool homeRun, groundRule, foulBall;
    float hrDistance;
    Vec3f landingMark;        // predicted landing spot (HUD marker)
    Vec3f interceptPos;       // where the chaser expects to field the ball
    float interceptTime;      // play time of that interception
    bool interceptAir;        // ball can be caught before it touches the ground
    bool showLanding;

    // pitch / swing
    Pitch pitch;
    Swing swing;
    int selPitch;             // user-selected pitch type
    Vec3f aim;                // user aim point (x, y on the plate plane)
    float meterPos;           // 0..1 needle
    bool meterStopped;
    float pciX, pciY;         // zone batting cursor
    float cpuPitchDelay;
    bool cpuWillSwing;
    float cpuSwingTime;
    int callResult;           // PK_* for PH_PITCH_END
    bool lastPitchSwing;

    // play bookkeeping
    int outsThisPlay;
    int playOutsBefore;
    bool thirdOutForce;       // third out was a force (or batter before 1B)
    float thirdOutTime;
    bool errorOnPlay;
    int batterBaseAtError;
    bool forceOutOnPlay;
    bool batterOut;
    int playKind;
    int runsScoredPlay;
    float launchDeg, exitMph, sprayDeg;
    float playEndTimer;
    int chaser;               // fielder chasing the ball
    int userFielder;          // fielder the user controls (-1 none)
    bool userBatting, userPitching;

    // presentation
    int camMode;
    Camera cam;
    char banner[40];
    char banner2[40];
    float bannerTime;
    char feedback[24];        // swing timing feedback ("PERFECT", "EARLY"...)
    float feedbackTime;
    float hrCelebrate;
    float playCamD;           // ball-in-play camera distance (adapts to fit runners and ball)
    // umpire calls shown over the bases: OUT on every out, SAFE when a runner
    // beats a throw or a fielder with the ball to the bag
    struct BaseCall {
        Vec3f pos;
        float time;       // seconds left on screen
        bool out;
    } calls[4];
    bool paused;

    // modes
    PracticeStats prac;
    bool modeDone;            // derby over
    // per-game counters (for career stats)
    int userHits, userAB, userHR, userK;
    float userLongest;
};

extern Game g;

// ---------------------------------------------------------------- module APIs
// Declared in the per-module headers; included here so that code which works
// with the shared Game state sees the whole gameplay API.
#include "game.h"
#include "pitching.h"
#include "batting.h"
#include "fielding.h"
#include "baserunning.h"
#include "ai.h"

#endif
