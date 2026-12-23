#pragma once

#include "th10/enemy/ecl/vm.h"

// Reads the operands of the instruction that the active VM of an enemy
// runs, through the variables they name, and holds the stack helpers that
// the opcode handlers share.

// Names the enemy's variables, which an operand that is a variable
// (ECL_INSTR) names with its negative values other than -1. One that the
// port cannot read yet fails the run. The I and F ones are its four int and
// four float variables; F reads as the ints truncated, I as floats.
typedef enum {
    ECL_VAR_RANDOM_U32 = -10000,
    ECL_VAR_RANDOM_UNIT = -9999,
    ECL_VAR_RANDOM_ANGLE = -9998, // a float; reads as 0 for an int
    ECL_VAR_X = -9997,
    ECL_VAR_Y = -9996,
    ECL_VAR_ABS_X = -9995,
    ECL_VAR_ABS_Y = -9994,
    ECL_VAR_REL_X = -9993,
    ECL_VAR_REL_Y = -9992,
    ECL_VAR_PLAYER_X = -9991,
    ECL_VAR_PLAYER_Y = -9990,
    ECL_VAR_PLAYER_ANGLE = -9989, // from the enemy; reads as 0 for an int
    ECL_VAR_TIME = -9988, // the enemy's frame count
    ECL_VAR_RANDOM_SIGNED = -9987,
    ECL_VAR_TIMED_OUT = -9986,
    ECL_VAR_I0 = -9985,
    ECL_VAR_I1 = -9984,
    ECL_VAR_I2 = -9983,
    ECL_VAR_I3 = -9982,
    ECL_VAR_F0 = -9981,
    ECL_VAR_F1 = -9980,
    ECL_VAR_F2 = -9979,
    ECL_VAR_F3 = -9978,
    ECL_VAR_X_2 = -9977, // -9977 to -9972 read as -9997 to -9992
    ECL_VAR_REL_Y_2 = -9972,
    ECL_VAR_ABS_ANGLE = -9971,
    ECL_VAR_REL_ANGLE = -9970,
    ECL_VAR_ABS_SPEED = -9969,
    ECL_VAR_REL_SPEED = -9968,
    ECL_VAR_ABS_RADIUS = -9967,
    ECL_VAR_REL_RADIUS = -9966,
    ECL_VAR_PLAYER_X_2 = -9965,
    ECL_VAR_PLAYER_Y_2 = -9964,
    ECL_VAR_BOSS_X = -9963, // of boss 0, which must be set
    ECL_VAR_BOSS_Y = -9962,
    ECL_VAR_SPRITE_VALUE = -9961, // sprite 0's script; 0 for a float
    ECL_VAR_RANK = -9960,
    ECL_VAR_DIFFICULTY = -9959,
    ECL_VAR_MOVE_ANGLE = -9958, // of the last frame's movement
    ECL_VAR_ONE = -9957,
    ECL_VAR_PLAYER_ANGLE_ABS = -9956, // as -9989, from the abs position
    ECL_VAR_PLAYER_ANGLE_REL = -9955, // as -9989, from the rel position
    ECL_VAR_LIFE = -9954,
    ECL_VAR_EASY = -9953, // 1 on that difficulty, else 0
    ECL_VAR_NORMAL = -9952,
    ECL_VAR_HARD = -9951,
    ECL_VAR_LUNATIC = -9950,
} ECL_VAR;

// Return operand n of instr, read through the variable it names.
int32_t EnemyEcl_GetIntArg(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);
float EnemyEcl_GetFloatArg(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);

// Return value, or the variable it names when it is operand n of instr.
// Unlike the reads above, a -1 that finds the stack empty reads as -1.
int32_t EnemyEcl_GetIntOperand(
    ENEMY *enemy, const ECL_INSTR *instr, int32_t value, int32_t n);
float EnemyEcl_GetFloatOperand(
    ENEMY *enemy, const ECL_INSTR *instr, float value, int32_t n);

// Return the variable that operand n of instr names, which must be one of
// the frame or an I or an F of the enemy.
int32_t *EnemyEcl_GetIntVar(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);
float *EnemyEcl_GetFloatVar(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);

// Return the value from low, at rank -1024, to high, at rank 1024, that the
// rank selects.
int32_t EnemyEcl_LerpRank(int32_t low, int32_t high);
float EnemyEcl_LerpRankFloat(float low, float high);

// Push the tagged value of type, 'i' or 'f', and its word on the stack of
// vm.
void EnemyEcl_StackPushInt(ECL_VM *vm, int32_t value);
void EnemyEcl_StackPushFloat(ECL_VM *vm, float value);

// Pop a tagged value from the stack of vm, converted to the type read:
// an 'f' to an int truncates, an 'i' to a float rounds. An empty stack
// leaves *out unchanged.
void EnemyEcl_StackPopInt(ECL_VM *vm, int32_t *out);
void EnemyEcl_StackPopFloat(ECL_VM *vm, float *out);

// Pops the word on top of the stack of vm into *out, or leaves *out when
// the stack is empty. Returns whether it popped.
bool EnemyEcl_StackPopWord(ECL_VM *vm, int32_t *out);

// Pushes the word value on the stack of vm, untagged, unless the stack is
// full.
void EnemyEcl_StackPushWord(ECL_VM *vm, int32_t value);
