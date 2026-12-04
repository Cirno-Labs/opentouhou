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
