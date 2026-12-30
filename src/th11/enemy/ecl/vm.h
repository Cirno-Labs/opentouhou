#pragma once

#include "th11/enemy/ecl/file.h"

// Owns a root script VM and its auxiliary threads, borrowing the loaded
// program and the manager host. Destroy scripts before replacing the program.

#define ECL_STACK_SIZE 4096

typedef struct {
    uint8_t data[ECL_STACK_SIZE];
    int32_t sp;
    int32_t base;
} ECL_STACK;

typedef struct ECL_VM {
    float time;
    int32_t pc; // -1 when ended
    ECL_STACK stack;
    int32_t id;
    int32_t state;
    uint8_t rank;
    bool flag; // native thread bit; does not suspend scheduling
    struct ECL_VM *next;
} ECL_VM;

typedef enum { ECL_RUN_CONTINUE, ECL_RUN_DELETE } ECL_RUN;
typedef enum { ECL_STEP_NEXT, ECL_STEP_WAIT } ECL_STEP;
typedef struct ECL_SCRIPT ECL_SCRIPT;

// Implements the original manager virtual boundary. NEXT advances the current
// pc even if execute changed it; WAIT preserves the current pc and clock.
typedef struct {
    void *context;
    ECL_STEP (*execute)(
        void *context, ECL_SCRIPT *script, const ECL_INSTR *instr);
    int32_t (*read_int)(void *context, int32_t reference);
    int32_t *(*int_pointer)(void *context, int32_t reference);
    float (*read_float)(void *context, int32_t reference);
    float *(*float_pointer)(void *context, int32_t reference);
} ECL_HOST;

struct ECL_SCRIPT {
    ECL_VM root;
    ECL_VM *active;
    const ECL_HOST *host;
};

// Advances unknown instructions, reads zero globals and has no destinations.
extern const ECL_HOST g_EclBaseHost;

// Starts a root with an empty stack and no children. Invalid sub or host
// leaves the instance empty. Borrow host and context until destruction.
RESULT EnemyEcl_CreateScript(
    ECL_SCRIPT *script, int32_t sub, uint8_t rank, const ECL_HOST *host);

// Frees owned children and clears the script; safe for an empty instance.
void EnemyEcl_DestroyScript(ECL_SCRIPT *script);

// Runs root then children, snapshotting each next thread before execution.
// Returns DELETE immediately when root ends; restores active root after a pass.
ECL_RUN EnemyEcl_RunScript(ECL_SCRIPT *script, float delta);

// Replaces only the active VM's pc and time; an absent sub ends it.
void EnemyEcl_Restart(ECL_SCRIPT *script, int32_t sub);

// Frees all children without replacing the root.
void EnemyEcl_FreeChildren(ECL_SCRIPT *script);

// Transfers typed arguments from active into vm and saves return state.
// A missing target ends the caller and leaves vm active.
void EnemyEcl_Call(
    ECL_SCRIPT *script, ECL_VM *vm, const ECL_INSTR *instr, int32_t skip);

// Read arguments through frame offsets, -1 stack operands and host globals.
int32_t EnemyEcl_GetIntArg(
    ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t n);
float EnemyEcl_GetFloatArg(
    ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t n);

// Resolve value using logical argument n, including hardware-masked references.
int32_t EnemyEcl_GetIntOperand(
    ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t value, int32_t n);
float EnemyEcl_GetFloatOperand(
    ECL_SCRIPT *script, const ECL_INSTR *instr, float value, int32_t n);

// Return required destinations in the frame or host; absent pointers fail.
// Access these possibly unaligned four-byte storage locations through memcpy.
void *EnemyEcl_GetIntVar(ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t n);
void *EnemyEcl_GetFloatVar(
    ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t n);

// Push tagged values; raw words have no tag. Full stacks retain their contents.
void EnemyEcl_StackPushInt(ECL_VM *vm, int32_t value);
void EnemyEcl_StackPushFloat(ECL_VM *vm, float value);
void EnemyEcl_StackPushWord(ECL_VM *vm, int32_t value);

// Leave the output unchanged on empty pop; convert only known i/f tags.
void EnemyEcl_StackPopInt(ECL_VM *vm, int32_t *out);
void EnemyEcl_StackPopFloat(ECL_VM *vm, float *out);
bool EnemyEcl_StackPopWord(ECL_VM *vm, int32_t *out);
