#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Loads the scene's enemy script file (ECL): its subroutines, which the
// runner (ecl/vm.h) reads, and its timelines, which spawn the enemies.

#define ECL_ARG_COUNT 16
#define ECL_TIMELINE_COUNT 16
#define ECL_TIMELINE_ARG_COUNT 7

// Lists the opcodes: the name, the number and the handler of each, which
// ecl/vm.h declares as EnemyEcl_<handler>. An opcode outside the list does
// nothing.
// clang-format off
#define ECL_OPS(X)                                                 \
    X(DELETE,                        1,    Delete)                 \
    X(WAIT,                          2,    Wait)                   \
    X(NOP,                           3,    Nop)                    \
    X(JUMP,                          4,    Jump)                   \
    X(LOOP,                          5,    Loop)                   \
    X(SET_INT,                       6,    SetInt)                 \
    X(SET_FLOAT,                     7,    SetFloat)               \
    X(RANDOM_SIGN_INT,               8,    RandomSignInt)          \
    X(RANDOM_SIGN_FLOAT,             9,    RandomSignFloat)        \
    X(ADD_ASSIGN_INT,                10,   ArithAssignInt)         \
    X(SUB_ASSIGN_INT,                11,   ArithAssignInt)         \
    X(MUL_ASSIGN_INT,                12,   ArithAssignInt)         \
    X(DIV_ASSIGN_INT,                13,   ArithAssignInt)         \
    X(MOD_ASSIGN_INT,                14,   ArithAssignInt)         \
    X(ADD_ASSIGN_FLOAT,              15,   ArithAssignFloat)       \
    X(SUB_ASSIGN_FLOAT,              16,   ArithAssignFloat)       \
    X(MUL_ASSIGN_FLOAT,              17,   ArithAssignFloat)       \
    X(DIV_ASSIGN_FLOAT,              18,   ArithAssignFloat)       \
    X(MOD_ASSIGN_FLOAT,              19,   ArithAssignFloat)       \
    X(ADD_INT,                       20,   ArithInt)               \
    X(SUB_INT,                       21,   ArithInt)               \
    X(MUL_INT,                       22,   ArithInt)               \
    X(DIV_INT,                       23,   ArithInt)               \
    X(MOD_INT,                       24,   ArithInt)               \
    X(ADD_FLOAT,                     25,   ArithFloat)             \
    X(SUB_FLOAT,                     26,   ArithFloat)             \
    X(MUL_FLOAT,                     27,   ArithFloat)             \
    X(DIV_FLOAT,                     28,   ArithFloat)             \
    X(MOD_FLOAT,                     29,   ArithFloat)             \
    X(INCREMENT,                     30,   Increment)              \
    X(DECREMENT,                     31,   Increment)              \
    X(SIN,                           32,   Sin)                    \
    X(COS,                           33,   Cos)                    \
    X(ANGLE,                         34,   Angle)                  \
    X(LERP,                          35,   Lerp)                   \
    X(INTERPOLATE,                   36,   SetInterp)              \
    X(NORMALIZE_ANGLE,               37,   NormalizeAngle)         \
    X(POLAR_NORMALIZED,              38,   PolarNormalized)        \
    X(DISTANCE,                      39,   Distance)               \
    X(JUMP_EQUAL_INT,                40,   JumpIf)                 \
    X(JUMP_EQUAL_FLOAT,              41,   JumpIf)                 \
    X(JUMP_NOT_EQUAL_INT,            42,   JumpIf)                 \
    X(JUMP_NOT_EQUAL_FLOAT,          43,   JumpIf)                 \
    X(JUMP_LESS_INT,                 44,   JumpIf)                 \
    X(JUMP_LESS_FLOAT,               45,   JumpIf)                 \
    X(JUMP_LESS_EQUAL_INT,           46,   JumpIf)                 \
    X(JUMP_LESS_EQUAL_FLOAT,         47,   JumpIf)                 \
    X(JUMP_GREATER_INT,              48,   JumpIf)                 \
    X(JUMP_GREATER_FLOAT,            49,   JumpIf)                 \
    X(JUMP_GREATER_EQUAL_INT,        50,   JumpIf)                 \
    X(JUMP_GREATER_EQUAL_FLOAT,      51,   JumpIf)                 \
    X(CALL,                          52,   CallSub)                \
    X(RETURN,                        53,   Return)                 \
    X(CALL_SLOT,                     107,  CallSlot)               \
    X(START_THREAD,                  117,  StartThread)            \
    X(CALL_FUNC,                     118,  CallFunc)               \
    X(SET_FRAME_FUNC,                119,  SetFrameFunc)           \
    X(ADD_TIME,                      121,  AddTime)                \
    X(SET_NO_CALL_STACK,             126,  SetNoCallStack)         \
    X(POLAR,                         136,  Polar)
// clang-format on

// Selects what an instruction does.
#define ECL_OP_ENUM(name, value, handler) ECL_OP_##name = value,
typedef enum { ECL_OPS(ECL_OP_ENUM) } ECL_OP;
#undef ECL_OP_ENUM

// Holds one member per opcode, sized one past its number, so that the
// size of the union is one past the highest opcode.
#define ECL_OP_SIZE(name, value, handler) char name[value + 1];
typedef union {
    ECL_OPS(ECL_OP_SIZE)
} ECL_OP_SIZES;
#undef ECL_OP_SIZE

#define ECL_OP_COUNT ((int32_t)sizeof(ECL_OP_SIZES))

// Holds one argument word, which an opcode reads as an int or a float.
typedef union {
    int32_t i;
    float f;
} ECL_ARG;

// Holds one parsed instruction. Bit n of param_mask marks word n as a
// variable (ecl/vars.h). The instructions are writable: an opcode that
// writes to a word that names no variable writes the word itself.
typedef struct {
    int32_t time;
    int16_t opcode;
    uint16_t param_mask;
    int32_t target; // the instruction that a jump goes to
    ECL_ARG args[ECL_ARG_COUNT];
} ECL_INSTR;

// Holds the instructions of a subroutine. The last one has time -1 and
// never runs.
typedef struct {
    ECL_INSTR *instrs;
    int32_t count;
} ECL_SUB;

// Selects what a timeline instruction does.
typedef enum {
    ECL_TIMELINE_SPAWN = 0,
    ECL_TIMELINE_SPAWN_MIRRORED = 1,
    ECL_TIMELINE_SPAWN_IN_RANGE = 2,
    ECL_TIMELINE_SPAWN_ACROSS = 3,
    ECL_TIMELINE_SPAWN_IN_RANGE_MIRRORED = 4,
    ECL_TIMELINE_SPAWN_ACROSS_MIRRORED = 5,
    ECL_TIMELINE_CALL_SLOT = 8,
    ECL_TIMELINE_WAIT_FOR_ENEMY = 10,
    ECL_TIMELINE_SPAWN_WITH_ARGS = 11,
    ECL_TIMELINE_SPAWN_WITH_ARGS_MIRRORED = 12,
    ECL_TIMELINE_SPAWN_AGAIN = 15, // as ECL_TIMELINE_SPAWN
} ECL_TIMELINE_OP;

// Holds one timeline instruction; other opcodes do nothing. The words of
// the spawns are the subroutine, x and y (or x from and to, or y alone for
// the ones across the play area), the life, the item and the score.
typedef struct {
    int32_t time; // negative ends the timeline
    int16_t opcode;
    ECL_ARG args[ECL_TIMELINE_ARG_COUNT];
} ECL_TIMELINE_INSTR;

// Holds the instructions of a timeline, the last one with a negative time.
typedef struct {
    ECL_TIMELINE_INSTR *instrs;
    int32_t count;
} ECL_TIMELINE;

// Loads path; a malformed file fails the load.
RESULT EnemyEcl_Load(const char *path);

// Frees the file.
void EnemyEcl_Free(void);

// Returns instruction pc of subroutine sub.
ECL_INSTR *EnemyEcl_GetInstr(int16_t sub, int32_t pc);

// Returns whether sub names a subroutine of the file.
bool EnemyEcl_IsSub(int32_t sub);

// Returns the number of timelines of the file.
int32_t EnemyEcl_GetTimelineCount(void);

// Returns timeline index of the file.
const ECL_TIMELINE *EnemyEcl_GetTimeline(int32_t index);
