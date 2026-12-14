#pragma once

#include "th09/enemy/ecl/vm.h"

// Reads the operands, arguments and variables of enemy scripts, and
// holds the helpers that several opcode handlers share.

// Returns value wrapped to 32 bits.
int32_t EnemyEcl_WrapInt(int64_t value);

// Return value, or the operand it names when bit is set in the mask of
// instr. Operands name the variables of the running context of enemy.
int32_t EnemyEcl_GetIntOperand(
    ENEMY *enemy, const ECL_INSTR *instr, int32_t value, uint16_t bit);
float EnemyEcl_GetFloatOperand(
    ENEMY *enemy, const ECL_INSTR *instr, float value, uint16_t bit);

// Return word n of instr, read through the variable it names. Where
// two operands of an opcode can both draw from the RNG, the handlers read
// them in the order of the decompilation.
int32_t EnemyEcl_GetIntArg(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);
float EnemyEcl_GetFloatArg(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);

// Returns the variable that word n of instr names, or the word itself.
int32_t *EnemyEcl_GetIntVar(ENEMY *enemy, ECL_INSTR *instr, int32_t n);

// Set the variable that word n of instr names, or the word itself.
void EnemyEcl_SetIntArg(
    ENEMY *enemy, ECL_INSTR *instr, int32_t n, int32_t value);
void EnemyEcl_SetFloatArg(
    ENEMY *enemy, ECL_INSTR *instr, int32_t n, float value);

// Return the halfword or byte at index of the words of instr.
int16_t EnemyEcl_GetArgShort(const ECL_INSTR *instr, int32_t index);
uint8_t EnemyEcl_GetArgByte(const ECL_INSTR *instr, int32_t index);

// Returns boss index of the side of enemy, or nullptr when there is none.
ENEMY *EnemyEcl_GetBoss(const ENEMY *enemy, int32_t index);

// Returns the number in the shared tables of sprite script script of
// enemy.anm, or of the other side's character's ANM when the enemy takes
// its scripts from there.
int32_t EnemyEcl_GetScript(const ENEMY *enemy, int32_t script);

// Runs the curves of the running context of enemy for one frame. Returns
// whether one of them moved the position of enemy.
bool EnemyEcl_RunInterps(ENEMY *enemy);

// Returns t eased by ease (ENEMY_EASE).
float EnemyEcl_ApplyEase(int32_t ease, float t);

// Copies the call arguments of side's file into vars. Operands 10061 to
// 10068 name those of enemy.ecl, so the character's file's stay zero.
// They last across loads.
void EnemyEcl_CopyCallArgs(SIDE_ID side, ECL_FILE file, ECL_VARS *vars);
