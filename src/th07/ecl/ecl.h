#pragma once

#include "th07/ecl/file.h"

#include "stg/timer.h"

#include <stdint.h>

// Runs the subroutines of the loaded enemy script file (ecl/file.h) on an
// enemy's state: its instructions, movement, timed shots, curves and
// pattern functions. Timers and movement run at GameTime_GetSpeed, which
// pattern functions 10 and 11 change. The shared variables 10037 to 10044
// last across loads, as in the original.

typedef struct ENEMY ENEMY;

#define ECL_INT_VAR_COUNT 12
#define ECL_FLOAT_VAR_COUNT 14
#define ECL_INTERP_COUNT 8

// Gives the bonus of each bullet that a cleared spell card turns into an
// item.
#define ECL_CLEAR_BONUS 8000

// Numbers the first ANM script of the enemy sprites.
#define ECL_FIRST_SCRIPT 0x900

// Hold the variables of one script; spawns and periodic calls copy them
// whole. Operands 10000-10003, 10012-10015 and 10029-10032 name ints 0 to
// 11; 10004-10011, 10072-10073 and 10033-10036 name floats 0 to 13.
typedef struct {
    int32_t ints[ECL_INT_VAR_COUNT];
    float floats[ECL_FLOAT_VAR_COUNT];
} ECL_VARS;

// Moves one variable along a curve over duration frames (opcode 27).
typedef struct {
    TIMER timer;
    int32_t duration;
    int32_t kind; // 0 to 6 linear, 7 Hermite
    int32_t ease; // ENEMY_EASE
    float from;
    float to;
    float tangent_from;
    float tangent_to;
    // Holds the file's float operand. One that names no float variable
    // takes the values itself.
    float var;
    bool active;
} ECL_INTERP;

// Holds where one enemy is in its script. A call or an interrupt saves
// the whole state.
typedef struct {
    int16_t sub;
    int32_t pc;
    TIMER timer;
    ECL_FUNC frame_func;
    int32_t frame_func_arg; // word 1 of its opcode 122
    ECL_VARS vars;
    TIMER wait; // holds the instructions while above 0 (opcode 45)
    ECL_INTERP interps[ECL_INTERP_COUNT];
    // Is set by the timed call of opcode 144. Its return copies vars to
    // the periodic vars of the enemy.
    bool in_timed_call;
} ECL_STATE;

// Tells what a frame of an enemy script asks of the enemy.
typedef enum {
    ECL_RUN_CONTINUE,
    ECL_RUN_DELETE,
} ECL_RUN;

// Tells the runner where the script goes after an instruction.
typedef enum {
    ECL_STEP_NEXT,
    ECL_STEP_JUMP,
    ECL_STEP_RESTART, // after a call, a return or an interrupt
    ECL_STEP_DELETE,
} ECL_STEP;

// Runs one pattern function for an enemy, with word 1 of the opcode 121 or
// 122 instruction that selected it.
typedef struct {
    void (*run)(ENEMY *enemy, int32_t arg);
} ECL_PATTERN;

// Holds the pattern function of each ECL_FUNC (ecl/patterns.c).
extern const ECL_PATTERN g_EclPatterns[ECL_FUNC_COUNT];

// Starts subroutine sub on state at its frame 0. Keeps the variables, the
// frame function, the curves and the timed call mark of state.
void Ecl_StartSub(ECL_STATE *state, int16_t sub);

// Runs a frame of the script of enemy: a pending interrupt or a due
// periodic call, the instructions due unless opcode 45's wait holds them,
// the movement and, while the enemy has life, the timed shots, the sprite
// direction, the frame function and the curves; then boss 0's spell card
// bonus. Returns ECL_RUN_DELETE once the script ends.
ECL_RUN Ecl_RunEnemy(ENEMY *enemy);

// Declares the handler of each opcode of ECL_OPS (ecl/file.h).
#define ECL_HANDLER_DECLARE(name, value, handler)                              \
    ECL_STEP Ecl_##handler(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);
ECL_OPS(ECL_HANDLER_DECLARE)
#undef ECL_HANDLER_DECLARE

// Ticks the bonus of the running spell card while enemy is boss 0.
void Ecl_UpdateSpellCardBonus(ENEMY *enemy);
