#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Owns a stage's SCPT program, its included programs and listed ANM files.
// Calls look up subroutines in the merged name table.

#define ECL_ANM_SLOT_BULLET 6
#define ECL_ANM_SLOT_FIRST_LISTED 8

// Names the core and named-target instructions. Other opcode numbers and
// their argument words remain unchanged for the host.
typedef enum {
    ECL_OP_NOP = 0,
    ECL_OP_DELETE = 1,
    ECL_OP_RETURN = 10,
    ECL_OP_CALL = 11,
    ECL_OP_JUMP = 12,
    ECL_OP_JUMP_ZERO = 13,
    ECL_OP_JUMP_NOT_ZERO = 14,
    ECL_OP_SPAWN_CHILD = 15,
    ECL_OP_SPAWN_CHILD_ID = 16,
    ECL_OP_KILL_CHILD = 17,
    ECL_OP_PAUSE_CHILD = 18,
    ECL_OP_RESUME_CHILD = 19,
    ECL_OP_SET_CHILD_STATE = 20,
    ECL_OP_KILL_CHILDREN = 21,
    ECL_OP_DEBUG_PRINT = 30,
    ECL_OP_STACK_ALLOC = 40,
    ECL_OP_STACK_FREE = 41,
    ECL_OP_PUSH_INT = 42,
    ECL_OP_POP_INT = 43,
    ECL_OP_PUSH_FLOAT = 44,
    ECL_OP_POP_FLOAT = 45,
    ECL_OP_ADD_INT = 50,
    ECL_OP_ADD_FLOAT = 51,
    ECL_OP_SUB_INT = 52,
    ECL_OP_SUB_FLOAT = 53,
    ECL_OP_MUL_INT = 54,
    ECL_OP_MUL_FLOAT = 55,
    ECL_OP_DIV_INT = 56,
    ECL_OP_DIV_FLOAT = 57,
    ECL_OP_MOD_INT = 58,
    ECL_OP_EQUAL_INT = 59,
    ECL_OP_EQUAL_FLOAT = 60,
    ECL_OP_NOT_EQUAL_INT = 61,
    ECL_OP_NOT_EQUAL_FLOAT = 62,
    ECL_OP_LESS_INT = 63,
    ECL_OP_LESS_FLOAT = 64,
    ECL_OP_LESS_EQUAL_INT = 65,
    ECL_OP_LESS_EQUAL_FLOAT = 66,
    ECL_OP_GREATER_INT = 67,
    ECL_OP_GREATER_FLOAT = 68,
    ECL_OP_GREATER_EQUAL_INT = 69,
    ECL_OP_GREATER_EQUAL_FLOAT = 70,
    ECL_OP_NOT_INT = 71,
    ECL_OP_NOT_FLOAT = 72,
    ECL_OP_OR = 73,
    ECL_OP_AND = 74,
    ECL_OP_BIT_XOR = 75,
    ECL_OP_BIT_OR = 76,
    ECL_OP_BIT_AND = 77,
    ECL_OP_DECREMENT = 78,
    ECL_OP_SIN = 79,
    ECL_OP_COS = 80,
    ECL_OP_POLAR = 81,
    ECL_OP_NORMALIZE_ANGLE = 82,
    ECL_OP_WAIT = 83,
    ECL_OP_NEGATE_INT = 84,
    ECL_OP_NEGATE_FLOAT = 85,
    ECL_OP_LENGTH_SQUARED = 86,
    ECL_OP_ANGLE = 87,
    ECL_OP_SQRT = 88,
    ECL_OP_SPAWN = 0x100,
    ECL_OP_SPAWN_ABS = 0x101,
    ECL_OP_SPAWN_MIRRORED = 0x104,
    ECL_OP_SPAWN_ABS_MIRRORED = 0x105,
    ECL_OP_SPAWN_NO_BOSS = 0x109,
    ECL_OP_SPAWN_ABS_NO_BOSS = 0x10a,
    ECL_OP_SPAWN_MIRRORED_NO_BOSS = 0x10b,
    ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS = 0x10c,
    ECL_OP_SPAWN_3D = 0x10e,
    ECL_OP_SPAWN_3D_NO_BOSS = 0x10f,
    ECL_OP_SET_INTERRUPT = 0x14e,
    ECL_OP_SET_TIME_CALLBACK = 0x155,
} ECL_OP;

typedef union {
    int32_t i;
    float f;
} ECL_ARG;

// The instruction header and its argument words; target is a converted
// instruction index or named subroutine index, or -1 when there is none.
typedef struct {
    int32_t time;
    int16_t opcode;
    uint16_t size;
    uint16_t param_mask;
    uint8_t rank_mask;
    uint8_t arg_count;
    int32_t target;
    ECL_ARG *args; // native numeric words, owned
    const uint8_t *payload; // names and type tags, borrowed until EnemyEcl_Free
    int32_t word_count;
} ECL_INSTR;

// Instructions run from first through first + count - 1. The instruction
// at first + count is a never-due sentinel, as the following sub's header.
typedef struct {
    const char *name;
    int32_t first;
    int32_t count;
} ECL_SUB;

// Loads stageNN.ecl, its includes and ANM list; frees the previous program.
// Malformed files fail the load; unresolved names keep target -1 until
// the runner attempts to call them.
RESULT EnemyEcl_Load(int32_t stage);

// Like EnemyEcl_Load, for a named root program.
RESULT EnemyEcl_LoadFile(const char *path);

// Frees programs and listed ANMs, leaving the bullet ANM slot borrowed.
void EnemyEcl_Free(void);

// Returns the named subroutine's index, or -1 when it is absent.
int32_t EnemyEcl_FindSub(const char *name);

// Returns the subroutine at an existing index.
const ECL_SUB *EnemyEcl_GetSub(int32_t sub);

// Returns the number of loaded subroutines.
int32_t EnemyEcl_GetSubCount(void);

// Returns the instruction at an existing index.
ECL_INSTR *EnemyEcl_GetInstr(int32_t index);

// Returns the ANM slot of the file selected by a script, or -1 when no
// file was listed there. File 0 selects the borrowed bullet ANM.
int32_t EnemyEcl_GetAnmSlot(int32_t file);
