#pragma once

#include "th07/enemy/ecl/file.h"
#include "th07/enemy/manager.h"

#include "stg/timer.h"

#include <stdint.h>

// Runs the subroutines of the loaded enemy script file (ecl/file.h) on an
// enemy's state: its instructions, movement, timed shots, curves and
// pattern functions. Timers and movement run at GameTime_GetSpeed, which
// pattern functions 10 and 11 change. The shared variables 10037 to 10044
// last across loads, as in the original.

// Gives the bonus of each bullet that a cleared spell card turns into an
// item.
#define ECL_CLEAR_BONUS 8000

// Numbers the first ANM script of the enemy sprites.
#define ECL_FIRST_SCRIPT 0x900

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
extern const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT];

// Starts subroutine sub on state at its frame 0. Keeps the variables, the
// frame function, the curves and the timed call mark of state.
void EnemyEcl_StartSub(ECL_STATE *state, int16_t sub);

// Runs a frame of the script of enemy: a pending interrupt or a due
// periodic call, the instructions due unless opcode 45's wait holds them,
// the movement and, while the enemy has life, the timed shots, the sprite
// direction, the frame function and the curves; then boss 0's spell card
// bonus. Returns ECL_RUN_DELETE once the script ends.
ECL_RUN EnemyEcl_RunEnemy(ENEMY *enemy);

// Declares the handler of each opcode of ECL_OPS (ecl/file.h).
#define ECL_HANDLER_DECLARE(name, value, handler)                              \
    ECL_STEP EnemyEcl_##handler(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);
ECL_OPS(ECL_HANDLER_DECLARE)
#undef ECL_HANDLER_DECLARE

// Ticks the bonus of the running spell card while enemy is boss 0.
void EnemyEcl_UpdateSpellCardBonus(ENEMY *enemy);
