#pragma once

#include "th11/enemy/pool.h"

// Reads and writes the enemy variables that the ECL host serves to the
// script VM. The VM itself reads the stack and the arguments.

// Names the enemy's variables, which an operand that is a variable
// (ECL_INSTR) names with its negative values other than -1.
typedef enum {
    ECL_VAR_RANDOM_U32 = -10000,
    ECL_VAR_RANDOM_UNIT = -9999,
    // Reads as a random angle for a float and as 0 for an int.
    ECL_VAR_RANDOM_ANGLE = -9998,
    ECL_VAR_X = -9997,
    ECL_VAR_Y = -9996,
    ECL_VAR_ABS_X = -9995,
    ECL_VAR_ABS_Y = -9994,
    ECL_VAR_REL_X = -9993,
    ECL_VAR_REL_Y = -9992,
    ECL_VAR_PLAYER_X = -9991,
    ECL_VAR_PLAYER_Y = -9990,
    // Reads as the angle from the enemy to the player for a float and as 0
    // for an int.
    ECL_VAR_PLAYER_ANGLE = -9989,
    // Counts the enemy's frames.
    ECL_VAR_TIME = -9988,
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
    // Reads -9977 to -9972 as -9997 to -9992.
    ECL_VAR_X_2 = -9977,
    ECL_VAR_Y_2 = -9976,
    ECL_VAR_ABS_X_2 = -9975,
    ECL_VAR_ABS_Y_2 = -9974,
    ECL_VAR_REL_X_2 = -9973,
    ECL_VAR_REL_Y_2 = -9972,
    ECL_VAR_ABS_ANGLE = -9971,
    ECL_VAR_REL_ANGLE = -9970,
    ECL_VAR_ABS_SPEED = -9969,
    ECL_VAR_REL_SPEED = -9968,
    ECL_VAR_ABS_RADIUS = -9967,
    ECL_VAR_REL_RADIUS = -9966,
    ECL_VAR_PLAYER_X_2 = -9965,
    ECL_VAR_PLAYER_Y_2 = -9964,
    // Reads boss 0, which must be set.
    ECL_VAR_BOSS_X = -9963,
    ECL_VAR_BOSS_Y = -9962,
    // Reads sprite 0's script as an int and 0 as a float.
    ECL_VAR_SPRITE_VALUE = -9961,
    ECL_VAR_RANK = -9960,
    ECL_VAR_DIFFICULTY = -9959,
    // Holds the angle of the last frame's movement.
    ECL_VAR_MOVE_ANGLE = -9958,
    ECL_VAR_ONE = -9957,
    // Reads as ECL_VAR_PLAYER_ANGLE does, from the abs position.
    ECL_VAR_PLAYER_ANGLE_ABS = -9956,
    // Reads as ECL_VAR_PLAYER_ANGLE does, from the rel position.
    ECL_VAR_PLAYER_ANGLE_REL = -9955,
    ECL_VAR_LIFE = -9954,
    // Reads 1 on that difficulty, else 0.
    ECL_VAR_EASY = -9953,
    ECL_VAR_NORMAL = -9952,
    ECL_VAR_HARD = -9951,
    ECL_VAR_LUNATIC = -9950,
    // Names the pool's variables, which every enemy shares.
    ECL_VAR_G0 = -9949,
    ECL_VAR_G1 = -9948,
    ECL_VAR_G2 = -9947,
    ECL_VAR_ENEMY_COUNT = -9946,
    // Holds the character times PARTNER_COUNT plus the partner.
    ECL_VAR_SHOT_TYPE = -9945,
    ECL_VAR_PLAYER_DISTANCE = -9944,
    // Names boss 0's I and F variables.
    ECL_VAR_BOSS_I0 = -9943,
    ECL_VAR_BOSS_I1 = -9942,
    ECL_VAR_BOSS_I2 = -9941,
    ECL_VAR_BOSS_I3 = -9940,
    ECL_VAR_BOSS_F0 = -9939,
    ECL_VAR_BOSS_F1 = -9938,
    ECL_VAR_BOSS_F2 = -9937,
    ECL_VAR_BOSS_F3 = -9936,
    // Names the enemy's F variables after the fourth.
    ECL_VAR_F4 = -9935,
    ECL_VAR_F5 = -9934,
    ECL_VAR_F6 = -9933,
    ECL_VAR_F7 = -9932,
} ECL_VAR;

// Returns the int variable that reference names. A reference that names
// no variable reads as 0, or as a float variable truncated.
int32_t EnemyEcl_ReadGlobalInt(ENEMY *enemy, int32_t reference);

// Returns the float variable that reference names, or an int variable
// converted. A reference that names no variable reads as 0.
float EnemyEcl_ReadGlobalFloat(ENEMY *enemy, int32_t reference);

// Returns the storage of the int or float variable that reference names,
// or null for a variable that the scripts cannot write.
int32_t *EnemyEcl_GlobalIntPointer(ENEMY *enemy, int32_t reference);
float *EnemyEcl_GlobalFloatPointer(ENEMY *enemy, int32_t reference);
