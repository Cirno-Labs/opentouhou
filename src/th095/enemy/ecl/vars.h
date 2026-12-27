#pragma once

#include "th095/enemy/ecl/vm.h"

#include <stdint.h>

// Reads the operands of enemy scripts: the words of instructions, the
// variables they name and the call arguments that calls hand on.

// The schedules of opcode 115 whose photo counts the scripts read.
#define ECL_SCHEDULE_VAR_COUNT 4

// Names the variables that a word names when its mask bit is set: those
// of the running context of the enemy (ECL_VARS), its state and Aya's.
// Each one that ends on _0 starts a range, as long as its comment says.
typedef enum {
    ECL_VAR_INT_0 = 10000, // ECL_LOCAL_VAR_COUNT
    ECL_VAR_FLOAT_0 = 10008, // ECL_LOCAL_VAR_COUNT
    ECL_VAR_RANDOM_U31 = 10016,
    ECL_VAR_RANDOM_F32 = 10017,
    ECL_VAR_RANDOM_I32 = 10018,
    ECL_VAR_RANDOM_F32_SIGNED = 10019,
    ECL_VAR_EXTRA_INT_0 = 10020, // ECL_EXTRA_VAR_COUNT
    ECL_VAR_POS_X = 10026,
    ECL_VAR_POS_Y = 10027,
    ECL_VAR_POS_Z = 10028,
    ECL_VAR_PLAYER_X = 10029,
    ECL_VAR_PLAYER_Y = 10030,
    ECL_VAR_PLAYER_Z = 10031,
    ECL_VAR_ANGLE_TO_PLAYER = 10032,
    ECL_VAR_TIMER = 10033,
    ECL_VAR_DISTANCE_TO_PLAYER = 10034,
    ECL_VAR_LIFE = 10035,
    ECL_VAR_ARG_INT_0 = 10036, // ECL_CALL_ARG_COUNT
    ECL_VAR_ARG_FLOAT_0 = 10040, // ECL_CALL_ARG_COUNT
    ECL_VAR_CALL_INT_0 = 10044, // ECL_CALL_ARG_COUNT
    ECL_VAR_CALL_FLOAT_0 = 10048, // ECL_CALL_ARG_COUNT
    ECL_VAR_ANGLE = 10052,
    ECL_VAR_ANGULAR_VELOCITY = 10053,
    ECL_VAR_SPEED = 10054,
    ECL_VAR_ACCELERATION = 10055,
    ECL_VAR_ORBIT_RADIUS = 10056,
    ECL_VAR_MOVE_ORIGIN_X = 10057,
    ECL_VAR_MOVE_ORIGIN_Y = 10058,
    ECL_VAR_MOVE_ORIGIN_Z = 10059,
    ECL_VAR_ORBIT_ANGLE = 10060,
    ECL_VAR_ORBIT_ANGULAR_VELOCITY = 10061,
    ECL_VAR_MOVE_DELTA_X = 10062,
    ECL_VAR_MOVE_DELTA_Y = 10063,
    ECL_VAR_MOVE_DELTA_Z = 10064,
    ECL_VAR_RANDOM_ANGLE = 10065, // floats only
    ECL_VAR_ZERO = 10066, // a word of the enemy that nothing writes
    ECL_VAR_PHOTO_SLOT = 10067,
    ECL_VAR_POS_DELTA_X = 10068,
    ECL_VAR_POS_DELTA_Y = 10069,
    ECL_VAR_POS_DELTA_Z = 10070,
    ECL_VAR_SCHEDULE_PHOTO_0 = 10071, // ECL_SCHEDULE_VAR_COUNT
    ECL_VAR_ITEM = 10075,
    ECL_VAR_SCORE = 10076,
    ECL_VAR_EXTRA_FLOAT_0 = 10077, // ECL_EXTRA_VAR_COUNT
    ECL_VAR_PHOTOS = 10081,
    ECL_VAR_TARGET_X = 10082,
    ECL_VAR_TARGET_Y = 10083,
    ECL_VAR_PHOTOS_TAKEN = 10084,
    ECL_VAR_SHOT_ANGLE_TO_PLAYER = 10085, // floats only
} ECL_VAR;

// Return value, or the variable (ECL_VAR) that it names.
int32_t EnemyEcl_GetIntOperand(ENEMY *enemy, int32_t value);
float EnemyEcl_GetFloatOperand(ENEMY *enemy, float value);

// Return word n of instr, read through the operand that it names when
// bit n of its mask is set.
int32_t EnemyEcl_GetIntArg(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);
float EnemyEcl_GetFloatArg(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);

// Return the variable that word n of instr names when bit n of its mask
// is set, or else the word itself.
int32_t *EnemyEcl_GetIntVar(ENEMY *enemy, ECL_INSTR *instr, int32_t n);
float *EnemyEcl_GetFloatVar(ENEMY *enemy, ECL_INSTR *instr, int32_t n);

// Returns the variable that *word names, or word itself.
float *EnemyEcl_GetFloatVarOf(ENEMY *enemy, float *word);

// Returns the angle from pos to Aya, or a quarter turn on her.
float EnemyEcl_AngleToPlayer(VEC3 pos);

// Returns the call arguments that ECL_VAR_CALL_INT_0 and
// ECL_VAR_CALL_FLOAT_0 on set and that opcode 52 hands to the subroutine
// it calls.
const ECL_CALL_ARGS *EnemyEcl_GetCallArgs(void);

// Clears the call arguments.
void EnemyEcl_ResetCallArgs(void);
