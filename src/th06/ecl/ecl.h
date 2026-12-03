#pragma once

#include "th06/ecl/file.h"

#include "stg/timer.h"

#include <stdint.h>

// Runs the subroutines of the loaded enemy script file (ecl/file.h) on an
// enemy's state: its instructions, movement, timed shots and pattern
// functions.

typedef struct ENEMY ENEMY;

#define ECL_INT_VAR_COUNT 8
#define ECL_FLOAT_VAR_COUNT 4

// Holds where one enemy is in its script. A call or an interrupt saves
// the whole state on the stack of the enemy.
typedef struct {
    int16_t sub; // the subroutine that runs
    int32_t pc; // the next instruction of sub
    TIMER timer;
    ECL_FUNC frame_func; // runs each frame while the enemy has life
    // Hold the variables of the script. Operands -10001 to -10004 name
    // int_vars 0 to 3, -10005 to -10008 float_vars 0 to 3, and -10009 to
    // -10012 int_vars 4 to 7.
    int32_t int_vars[ECL_INT_VAR_COUNT];
    float float_vars[ECL_FLOAT_VAR_COUNT];
    int32_t compare; // the last comparison: -1 less, 0 equal, 1 greater
} ECL_STATE;

// Tells what a frame of an enemy script asks of the enemy.
typedef enum {
    ECL_RUN_CONTINUE,
    ECL_RUN_DELETE, // opcode 1
} ECL_RUN;

// Runs one pattern function for an enemy, with word 1 of the opcode 121
// instruction that selected it, or nullptr when it runs as the frame
// function.
typedef struct {
    void (*run)(ENEMY *enemy, const int32_t *arg);
} ECL_PATTERN;

// Holds the pattern function of each ECL_FUNC (ecl/patterns.c).
extern const ECL_PATTERN g_EclPatterns[ECL_FUNC_COUNT];

// Starts subroutine sub on state at its frame 0. Keeps the variables, the
// comparison and the frame function of state.
void Ecl_StartSub(ECL_STATE *state, int16_t sub);

// Runs a frame of the script of enemy: the instructions due, including
// calls, returns and interrupts, then the movement and, while the enemy
// has life, the timed shots, the sprite direction and the frame function.
ECL_RUN Ecl_RunEnemy(ENEMY *enemy);
