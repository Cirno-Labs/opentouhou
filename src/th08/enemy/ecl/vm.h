#pragma once

#include "th08/enemy/ecl/file.h"
#include "th08/enemy/pool.h"

#include <stdint.h>

// Runs the subroutines of the loaded enemy script file (ecl/file.h) on an
// enemy: its main context, then its threads, each with its own call
// stack; then the movement, the timed shots and the sprite's turns.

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

// Runs one pattern function for an enemy, with the opcode 136 or 137
// instruction that selected it.
typedef struct {
    void (*run)(ENEMY *enemy, const ECL_INSTR *instr);
} ECL_PATTERN;

// Holds the pattern function of each ECL_FUNC (ecl/patterns.c). A
// pattern function that has none fails the run.
extern const ECL_PATTERN g_EnemyEclPatterns[ECL_FUNC_COUNT];

// Starts subroutine sub on state at its frame 0, or does nothing when sub
// is negative. Keeps the variables, the frame function and the curves of
// state.
void EnemyEcl_StartSub(ECL_STATE *state, int16_t sub);

// Runs a frame of the scripts of enemy: in its main context, then in each
// thread, a pending interrupt, the instructions due unless opcode 2's wait
// holds them and, while the enemy has life, the frame function and the
// curves. Then come the movement and, while the enemy has life, the timed
// shots and the sprite's turns. An instruction is due when its difficulty
// mask has every bit of the difficulty's and of script.youkai_mask. An
// opcode that has no handler fails the run. Returns ECL_RUN_DELETE once
// the script ends.
ECL_RUN EnemyEcl_RunEnemy(ENEMY *enemy);

// Calls sub in the running context of enemy, to resume at instruction
// next: saves the context on the running call stack unless
// flags.no_call_stack is set, and gives the new one the shared call
// arguments (ecl/vars.h).
void EnemyEcl_Call(ENEMY *enemy, int32_t next, int16_t sub);

// Fires the pattern of instr, an opcode 96 to 104 instruction, from enemy
// (ecl/shots.c): with the rank's growth outside a spell card, and not at
// all when the flags of instr name the other youkai state or the player
// is nearer than shots.min_distance_sq.
void EnemyEcl_FireShot(ENEMY *enemy, const ECL_INSTR *instr);

// Declares the handler of each opcode of ECL_OPS (ecl/file.h).
#define ECL_HANDLER_DECLARE(name, value, handler)                              \
    ECL_STEP EnemyEcl_##handler(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);
ECL_OPS(ECL_HANDLER_DECLARE)
#undef ECL_HANDLER_DECLARE
