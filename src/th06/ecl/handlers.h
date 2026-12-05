#pragma once

#include "th06/ecl/ecl.h"

// Declares the handlers of the opcodes and the helpers that the files of
// ecl/ share. Only the files of ecl/ include it.

// Tells the runner where the script goes after an instruction.
typedef enum {
    ECL_STEP_NEXT,
    ECL_STEP_JUMP,
    ECL_STEP_RESTART, // after a call, a return or an interrupt
    ECL_STEP_DELETE,
} ECL_STEP;

#define ECL_HANDLER_DECLARE(name, value, handler)                              \
    ECL_STEP Ecl_##handler(ENEMY *enemy, ECL_INSTR *instr, int32_t *pc);
ECL_OPS(ECL_HANDLER_DECLARE)
#undef ECL_HANDLER_DECLARE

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

// Numbers the first ANM script of the enemy sprites.
#define ECL_FIRST_SCRIPT 0x100
