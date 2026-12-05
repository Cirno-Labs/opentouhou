#pragma once

#include "th07/ecl/ecl.h"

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

// Return value, or the operand it names when bit is set in the mask of
// instr.
int32_t Ecl_GetIntOperand(
    ENEMY *enemy, const ECL_INSTR *instr, int32_t value, uint16_t bit);
float Ecl_GetFloatOperand(
    ENEMY *enemy, const ECL_INSTR *instr, float value, uint16_t bit);

// Return word n of instr, read through the variable it names. Where
// two operands of an opcode can both draw from the RNG, the handlers read
// them in the order of the decompilation.
int32_t Ecl_GetIntArg(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);
float Ecl_GetFloatArg(ENEMY *enemy, const ECL_INSTR *instr, int32_t n);

// Returns the variable that word n of instr names, or the word itself.
int32_t *Ecl_GetIntVar(ENEMY *enemy, ECL_INSTR *instr, int32_t n);

// Sets the variable that word n of instr names, or the word itself.
void Ecl_SetIntArg(ENEMY *enemy, ECL_INSTR *instr, int32_t n, int32_t value);

// Return the halfword or byte at index of the words of instr.
int16_t Ecl_GetArgShort(const ECL_INSTR *instr, int32_t index);
uint8_t Ecl_GetArgByte(const ECL_INSTR *instr, int32_t index);

// Return the value from low to high that the rank selects, out of 32.
int32_t Ecl_LerpRank(int32_t low, int32_t high);
float Ecl_LerpRankFloat(float low, float high);

// Returns boss index, or nullptr when there is none.
ENEMY *Ecl_GetBoss(int32_t index);

// Runs the curves of the state of enemy for one frame.
void Ecl_RunInterps(ENEMY *enemy);

// Returns t eased by ease (ENEMY_EASE).
float Ecl_ApplyEase(int32_t ease, float t);

// Copies the shared variables 10037 to 10044 into vars.
void Ecl_CopySharedVars(ECL_VARS *vars);

// Gives the bonus of each bullet that a cleared spell card turns into an
// item.
#define ECL_CLEAR_BONUS 8000

// Ticks the bonus of the running spell card while enemy is boss 0.
void Ecl_UpdateSpellCardBonus(ENEMY *enemy);

// Numbers the first ANM script of the enemy sprites.
#define ECL_FIRST_SCRIPT 0x900
