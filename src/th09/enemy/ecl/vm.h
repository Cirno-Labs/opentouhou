#pragma once

#include "th09/enemy/ecl/file.h"
#include "th09/enemy/pool.h"

#include <stdint.h>

// Runs the subroutines of an enemy's script files (ecl/file.h): its main
// context, then its threads, each with its own call stack; then the
// movement, the timed shots and the sprite's turns.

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
    ECL_STEP_END_THREAD, // a return at the bottom of a thread's stack
} ECL_STEP;

// Runs one function for an enemy, with the opcode 136 or 137 instruction
// that selected it.
typedef struct {
    void (*run)(ENEMY *enemy, const ECL_INSTR *instr);
} ECL_PATTERN;

// Holds the function of each ECL_FUNC (ecl/patterns.c).
extern const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT];

// Starts subroutine sub of file on state at its frame 0, or does nothing
// when sub is negative. Keeps the variables, the frame function and the
// curves of state.
void EnemyEcl_StartSub(ECL_STATE *state, ECL_FILE file, int16_t sub);

// Runs a frame of the scripts of enemy: in its main context, then in each
// thread, a pending interrupt, the instructions due unless opcode 2's wait
// holds them and, while the enemy has life, the frame function and the
// curves. Then come the movement and, while the enemy has life, the timed
// shots and the sprite's turns. An instruction is due when its difficulty
// mask has every bit of ECL_DIFFICULTY_MASK and of
// script.difficulty_mask_extra. Returns ECL_RUN_DELETE once the script
// ends.
ECL_RUN EnemyEcl_RunEnemy(ENEMY *enemy);

// Calls sub of the running context's file in the running context of
// enemy, to resume at instruction next: saves the context on the running
// call stack unless flags.no_call_stack is set, and gives the new one that
// file's call arguments (ecl/vars.h).
void EnemyEcl_Call(ENEMY *enemy, int32_t next, int16_t sub);

// Fires the pattern of instr, an opcode 96 to 104 instruction, from enemy
// (ecl/shots.c).
void EnemyEcl_FireShot(ENEMY *enemy, const ECL_INSTR *instr);

// Declares the handler of each opcode of ECL_OPS (ecl/file.h).
#define ECL_HANDLER_DECLARE(name, value, handler)                              \
    ECL_STEP EnemyEcl_##handler(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);
ECL_OPS(ECL_HANDLER_DECLARE)
#undef ECL_HANDLER_DECLARE
