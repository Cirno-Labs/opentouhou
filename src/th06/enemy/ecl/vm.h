#pragma once

#include "th06/enemy/ecl/file.h"
#include "th06/enemy/manager.h"

#include "stg/timer.h"

#include <stdint.h>

// Runs the subroutines of the loaded enemy script file (ecl/file.h) on an
// enemy's state: its instructions, movement, timed shots and pattern
// functions.

// Numbers the first ANM script of the enemy sprites.
#define ECL_FIRST_SCRIPT 0x100

// Tells what a frame of an enemy script asks of the enemy.
typedef enum {
    ECL_RUN_CONTINUE,
    ECL_RUN_DELETE, // opcode 1
} ECL_RUN;

// Tells the runner where the script goes after an instruction.
typedef enum {
    ECL_STEP_NEXT,
    ECL_STEP_JUMP,
    ECL_STEP_RESTART, // after a call, a return or an interrupt
    ECL_STEP_DELETE,
} ECL_STEP;

// Runs one pattern function for an enemy, with word 1 of the opcode 121
// instruction that selected it, or nullptr when it runs as the frame
// function.
typedef struct {
    void (*run)(ENEMY *enemy, const int32_t *arg);
} ECL_PATTERN;

// Holds the pattern function of each ECL_FUNC (ecl/patterns.c).
extern const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT];

// Starts subroutine sub on state at its frame 0. Keeps the variables, the
// comparison and the frame function of state.
void EnemyEcl_StartSub(ECL_STATE *state, int16_t sub);

// Runs a frame of the script of enemy: the instructions due, including
// calls, returns and interrupts, then the movement and, while the enemy
// has life, the timed shots, the sprite direction and the frame function.
ECL_RUN EnemyEcl_RunEnemy(ENEMY *enemy);

// Declares the handler of each opcode of ECL_OPS (ecl/file.h).
#define ECL_HANDLER_DECLARE(name, value, handler)                              \
    ECL_STEP EnemyEcl_##handler(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);
ECL_OPS(ECL_HANDLER_DECLARE)
#undef ECL_HANDLER_DECLARE
