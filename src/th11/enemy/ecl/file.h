#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Owns a stage's SCPT program, its included programs and listed ANM files.
// Calls look up subroutines in the merged name table.

#define ECL_ANM_SLOT_BULLET 6
#define ECL_ANM_SLOT_FIRST_LISTED 8

// Opcodes whose layout the loader reads. Other instruction numbers and
// their argument words remain unchanged for the runner.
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
    ECL_OP_STACK_ALLOC = 40,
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
