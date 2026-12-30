#pragma once

#include "th095/anm.h"
#include "th095/enemy/ecl/file.h"
#include "th095/frame_timer.h"

#include <stdint.h>

// Runs an enemy's script: its main context, then its threads, each with
// its own call stack; then its curves, its movement, its timed shots and
// its sprite's turns.

// The I and F variables of a context, and its extra ones (ecl/vars.h).
#define ECL_LOCAL_VAR_COUNT 8
#define ECL_EXTRA_VAR_COUNT 4
#define ECL_CALL_ARG_COUNT 4
#define ECL_INTERP_COUNT 8
#define ECL_STACK_DEPTH 16
#define ECL_THREAD_COUNT 16
#define ECL_SLOT_COUNT 32
#define ECL_SCHEDULE_COUNT 10

// The subroutine slots that the scene starts on its photo targets: as its
// time runs out, and as its last photo is taken.
#define ECL_SLOT_TIMEOUT 30
#define ECL_SLOT_PHOTO_LIMIT 31

typedef struct ENEMY ENEMY;

// Holds the arguments that a call hands to the subroutine it starts.
typedef struct {
    int32_t ints[ECL_CALL_ARG_COUNT];
    float floats[ECL_CALL_ARG_COUNT];
} ECL_CALL_ARGS;

// Holds the variables of a context (ecl/vars.h).
typedef struct {
    int32_t ints[ECL_LOCAL_VAR_COUNT];
    float floats[ECL_LOCAL_VAR_COUNT];
    int32_t extra_ints[ECL_EXTRA_VAR_COUNT];
    float extra_floats[ECL_EXTRA_VAR_COUNT];
    ECL_CALL_ARGS args;
} ECL_VARS;

// Selects the ease of a curve and of a timed move; others are linear.
typedef enum {
    ECL_EASE_LINEAR = 0,
    ECL_EASE_IN_QUADRATIC = 1,
    ECL_EASE_IN_CUBIC = 2,
    ECL_EASE_IN_QUARTIC = 3,
    ECL_EASE_OUT_QUADRATIC = 4,
    ECL_EASE_OUT_CUBIC = 5,
    ECL_EASE_OUT_QUARTIC = 6,
} ECL_EASE;

// Holds a curve that opcode 36 runs on a float variable: curve 0 to 6 goes
// from params[0] to params[1], curve 7 is a Hermite curve of all four.
typedef struct {
    bool active;
    int32_t curve;
    FRAME_TIMER timer;
    int32_t duration;
    int32_t ease; // ECL_EASE
    float params[4];
    float var; // the variable that the curve sets
} ECL_INTERP;

// Selects a function that opcode 118 calls once, or that opcode 119 sets
// to run each frame (ecl/patterns.c).
typedef enum {
    ECL_FUNC_NONE = -1,
    // Bursts bullet.anm's death effect at the enemy, plays the death sound
    // and slows the game to a quarter.
    ECL_FUNC_DEATH = 0,
    // Spawns an enemy on subroutine 0, with life 1, at each bullet at
    // least 64 pixels wide.
    ECL_FUNC_WIDE_BULLET_ENEMIES = 1,
    // Redirects the bullets tagged extra_ints[2] along extra_floats[2] at
    // extra_floats[3], harmless and unphotographed, and changes the spell
    // card's background, clearing to transparent black.
    ECL_FUNC_REDIRECT_BULLETS = 2,
    // Restores every bullet and the spell card's background.
    ECL_FUNC_RESTORE_BULLETS = 3,
    // Turns the bullets tagged extra_ints[2] by extra_floats[2], at
    // extra_floats[3] unless it is -999 or less, and dims them.
    ECL_FUNC_TURN_BULLETS = 4,
    // Fades the unphotographed bullets tagged extra_ints[2] back in.
    ECL_FUNC_FADE_IN_BULLETS = 5,
    // Slows Aya's next step to a quarter within 32 pixels of the enemy,
    // easing back to full speed at 64, and puts the enemy's effect 0 at
    // it.
    ECL_FUNC_SLOW_AYA_NEAR = 6,
    // Puts the enemy's effects 0 and 1 24 pixels ahead of it along its
    // angle, in the play area's screen space, turned to its angle.
    ECL_FUNC_PLACE_MARKERS = 7,
    // Spawns script extra_ints[2] of the enemies' ANM file at the enemy
    // with its sprite, flip and rotation.
    ECL_FUNC_COPY_SPRITE = 8,
    // Shakes the play area by ints[0] pixels, rising over ints[1]
    // frames, holding for ints[2] and falling over ints[3].
    ECL_FUNC_SHAKE = 9,
    // Fires a beam from the enemy's shot position along extra_floats[2],
    // extra_floats[3] long, 16 wide, that holds 40 frames, drawn with
    // script extra_ints[2] of the enemies' ANM file.
    ECL_FUNC_BEAM_40 = 10,
    // Sets the game's speed to floats[7].
    ECL_FUNC_SET_SPEED = 11,
    // Sends interrupt 2 to the spell card's background, which changes its
    // look.
    ECL_FUNC_SPELL_BACKGROUND_CHANGE = 12,
    // Sends interrupt 3 to the spell card's background, which restores its
    // look, and restores the game's speed.
    ECL_FUNC_SPELL_BACKGROUND_RESTORE = 13,
    // Fires ECL_FUNC_BEAM_40's beam, holding 300 frames.
    ECL_FUNC_BEAM_300 = 14,
    // Mutes the sounds of g_Session->sounds_muted.
    ECL_FUNC_MUTE = 15,
    // Turns them back on.
    ECL_FUNC_UNMUTE = 16,
    // Fires ECL_FUNC_BEAM_40's beam, holding 120 frames.
    ECL_FUNC_BEAM_120 = 17,
    // Starts a photo transition (stage.h) at full speed.
    ECL_FUNC_PHOTO_TRANSITION_START = 18,
    // Ends the photo transition.
    ECL_FUNC_PHOTO_TRANSITION_END = 19,
    // Run each frame: while the camera aims at a photo target, starts a
    // photo transition of 120 frames, ended after 60, and moves the enemy
    // beside the viewfinder over 60 frames.
    ECL_FUNC_PHOTO_TRANSITION = 20,
    // Stops the behaviors of the bullets tagged extra int 2, at speed 4.5
    // along their angles.
    ECL_FUNC_RESET_BULLETS = 21,
    ECL_FUNC_COUNT = 22,
} ECL_FUNC;

// Runs a function for an enemy, with the instruction that called or set
// it.
typedef struct {
    void (*run)(ENEMY *enemy, const ECL_INSTR *instr);
} ECL_PATTERN;

// Holds the function of each ECL_FUNC, nullptr for the unported ones
// (ecl/patterns.c).
extern const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT];

// Holds where one context of an enemy's script is: its subroutine, the
// instruction and the time, which counts its frames.
typedef struct {
    int16_t sub;
    int32_t pc;
    FRAME_TIMER time;
    // Frames that the context waits before it runs on (opcode 2).
    FRAME_TIMER wait;
    // The function that runs each frame (opcode 119), ECL_FUNC_NONE for
    // none, and the instruction that set it.
    int32_t frame_func;
    const ECL_INSTR *frame_instr;
    ECL_VARS vars;
    ECL_INTERP interps[ECL_INTERP_COUNT];
    int32_t thread; // the thread's number plus 1, 0 for the main context
} ECL_STATE;

// Holds a thread that opcode 117 starts beside the main context, with its
// own call stack.
typedef struct {
    ECL_STATE state;
    ECL_STATE stack[ECL_STACK_DEPTH];
    int16_t depth;
} ECL_THREAD;

// Holds the photo marker that opcode 143 shows over a photo target for a
// time, and the pulse that opcode 144 shrinks over it.
typedef struct {
    bool shown;
    FRAME_TIMER timer;
    ANM_ID vm;
    ANM_ID pulse_vm;
    FRAME_TIMER pulse_timer;
    FRAME_TIMER pulse_duration;
} ECL_MARKER;

// Holds an enemy's script: the main context with its call stack, the
// threads, and the context that runs, whose variables the operands read.
typedef struct {
    ECL_STATE main;
    ECL_STATE stack[ECL_STACK_DEPTH];
    int16_t main_depth;
    ECL_THREAD *threads[ECL_THREAD_COUNT];
    ECL_STATE *state; // the running context
    ECL_STATE *running_stack; // the call stack of the running context
    int16_t depth; // of the running context's call stack
    bool no_call_stack; // calls and slots keep no context to return to
    // The subroutines of opcodes 107 and 108, and the slot that starts
    // as the main context runs, -1 for none.
    int16_t slots[ECL_SLOT_COUNT];
    int16_t pending_slot;
    int16_t capture_sub;
    // The photo counts at which the main context restarts on a subroutine
    // (opcode 115); -1 while the slot is free.
    int32_t schedule_photos[ECL_SCHEDULE_COUNT];
    int32_t schedule_subs[ECL_SCHEDULE_COUNT];
    ECL_MARKER marker;
} ECL_SCRIPT;

// Tells what a frame of an enemy script asks of the enemy.
typedef enum {
    ECL_RUN_CONTINUE,
    ECL_RUN_DELETE,
} ECL_RUN;

// Tells the runner where the script goes after an instruction.
typedef enum {
    ECL_STEP_NEXT,
    ECL_STEP_JUMP, // to *pc, at the time that the handler set
    ECL_STEP_RESTART, // after a call: runs the running context afresh
    ECL_STEP_DELETE,
    ECL_STEP_END_CONTEXT, // a return at the bottom of a call stack
} ECL_STEP;

// Clears script to no subroutine, no slots and no schedules.
void EnemyEcl_Init(ECL_SCRIPT *script);

// Starts subroutine sub on state at its frame 0, or does nothing when sub
// is negative.
void EnemyEcl_StartSub(ECL_STATE *state, int16_t sub);

// Frees the threads of script.
void EnemyEcl_FreeThreads(ECL_SCRIPT *script);

// Runs a frame of the scripts of enemy, its threads included, then its
// movement and its sprite. Returns ECL_RUN_DELETE once the script ends.
ECL_RUN EnemyEcl_RunEnemy(ENEMY *enemy);

// Declares the handler of each opcode of ECL_OPS (ecl/file.h).
#define ECL_HANDLER_DECLARE(name, value, handler)                              \
    ECL_STEP EnemyEcl_##handler(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);
ECL_OPS(ECL_HANDLER_DECLARE)
#undef ECL_HANDLER_DECLARE

// Clamps the position of enemy into its bounds while bounded is set
// (ecl/move.c).
void EnemyEcl_ClampPos(ENEMY *enemy);

// Moves enemy by its velocity, mirrored in x when it is mirrored, and
// keeps the movement in pos_delta (ecl/move.c).
void EnemyEcl_ApplyVelocity(ENEMY *enemy);

// Sets the velocity of enemy for the frame from its move (ecl/move.c).
void EnemyEcl_UpdateMovement(ENEMY *enemy);

// Turns the sprite of enemy to its scripts for moving left, right or not
// at all (ecl/anm.c).
void EnemyEcl_UpdateTurn(ENEMY *enemy);

// Fires the held pattern of enemy each interval (ecl/shots.c).
void EnemyEcl_UpdateShots(ENEMY *enemy);
