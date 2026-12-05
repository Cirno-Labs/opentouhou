#pragma once

#include "th06/enemy/ecl/ecl.h"

// Reads the operands, arguments and variables of enemy scripts, and
// holds the helpers that several opcode handlers share.

// Returns value wrapped to 32 bits.
int32_t Ecl_WrapInt(int64_t value);

// Return word index of instr as a float, or the halfword or byte at
// index.
float Ecl_GetArgFloat(const ECL_INSTR *instr, int32_t index);
int16_t Ecl_GetArgShort(const ECL_INSTR *instr, int32_t index);
uint8_t Ecl_GetArgByte(const ECL_INSTR *instr, int32_t index);

// Returns words index to index + 2 of instr as a vector.
VEC3 Ecl_GetArgVec3(const ECL_INSTR *instr, int32_t index);

// Return the value from low to high that the rank selects, out of 32.
float Ecl_LerpRankFloat(float low, float high);
int32_t Ecl_LerpRank(int32_t low, int32_t high);

// Return the value of an operand: a variable it names, or the operand
// itself. A float operand names a variable by its value truncated to an
// int, and reads the bits of an int variable.
int32_t Ecl_GetIntOperand(ENEMY *enemy, void *operand);
float Ecl_GetFloatOperand(ENEMY *enemy, void *operand);

// Copies the bits of operand src into variable dst. A src that names a
// variable is read through it, even when it is a computed value whose
// bits happen to name one.
void Ecl_StoreVar(ENEMY *enemy, int32_t dst, void *src);
