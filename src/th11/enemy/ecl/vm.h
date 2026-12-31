#pragma once

#include "th11/enemy/ecl/file.h"

// Runs the subroutines of the loaded ECL files (ecl/file.h) on an enemy: a
// root VM and the child VMs it spawns, each with its own time, scratch
// stack and rank bit. A host runs the enemy's own opcodes.

#define ECL_STACK_SIZE 4096

// Holds a VM's scratch stack.
typedef struct {
    uint8_t data[ECL_STACK_SIZE];
    int32_t sp;
    // Holds the offset of the current call's frame, which variables index.
    int32_t base;
} ECL_STACK;

// Holds a VM.
typedef struct ECL_VM {
    float time;
    int32_t pc; // the instruction index, -1 once the VM has ended
    ECL_STACK stack;
    int32_t id; // the child id that the _CHILD opcodes look for; root -1
    int32_t state; // set by SET_CHILD_STATE
    uint8_t rank;
    // Set by PAUSE_CHILD and cleared by RESUME_CHILD. The VM runs either way.
    bool flag;
    struct ECL_VM *next; // the next child; the root's is the newest
} ECL_VM;

typedef enum { ECL_RUN_CONTINUE, ECL_RUN_DELETE } ECL_RUN;
typedef enum { ECL_STEP_NEXT, ECL_STEP_WAIT } ECL_STEP;
typedef struct ECL_SCRIPT ECL_SCRIPT;

// Holds the calls through which a script reaches its enemy.
typedef struct {
    void *context;
    // Runs an opcode that the VM does not know. ECL_STEP_NEXT moves on from
    // the pc, even one that execute changed. ECL_STEP_WAIT runs the same
    // instruction again next frame.
    ECL_STEP (*execute)(
        void *context, ECL_SCRIPT *script, const ECL_INSTR *instr);
    // Reads the enemy variable that a negative reference names.
    int32_t (*read_int)(void *context, int32_t reference);
    // Returns the storage of the enemy variable, or null if it has none.
    int32_t *(*int_pointer)(void *context, int32_t reference);
    float (*read_float)(void *context, int32_t reference);
    float *(*float_pointer)(void *context, int32_t reference);
} ECL_HOST;

// Holds an enemy's VMs: the root, then its children on the root's list.
struct ECL_SCRIPT {
    ECL_VM root;
    // Points at the VM running, whose operands the calls below read.
    ECL_VM *active;
    const ECL_HOST *host;
};

// Skips every opcode it runs, reads 0 for every variable and has no storage
// for them.
extern const ECL_HOST g_EclBaseHost;

// Starts subroutine sub on the root VM of script at time 0, with an empty
// stack, no children and rank bit rank. Fails if sub does not exist or host
// lacks a call. Destroy the script before loading other files.
RESULT EnemyEcl_CreateScript(
    ECL_SCRIPT *script, int32_t sub, uint8_t rank, const ECL_HOST *host);

// Frees the children of script and clears it.
void EnemyEcl_DestroyScript(ECL_SCRIPT *script);

// Runs a frame of script, the root then each child, advancing their time by
// delta. A child that ends is freed. Returns ECL_RUN_DELETE once the root
// has ended.
ECL_RUN EnemyEcl_RunScript(ECL_SCRIPT *script, float delta);

// Restarts the active VM at subroutine sub, at time 0. A sub that does not
// exist ends the VM.
void EnemyEcl_Restart(ECL_SCRIPT *script, int32_t sub);

// Frees the children of script.
void EnemyEcl_FreeChildren(ECL_SCRIPT *script);

// Calls subroutine instr->target in vm at time 0, passing the arguments of
// instr after the first skip. A target that does not exist ends the active
// VM and leaves vm active.
void EnemyEcl_Call(
    ECL_SCRIPT *script, ECL_VM *vm, const ECL_INSTR *instr, int32_t skip);

// Returns argument n of instr. A variable argument reads the frame for an
// offset of 0 or more, pops the stack for -1 and reads the host otherwise.
int32_t EnemyEcl_GetIntArg(
    ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t n);
float EnemyEcl_GetFloatArg(
    ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t n);

// Returns value as EnemyEcl_GetIntArg reads argument n, for an operand that
// is not stored in argument word n.
int32_t EnemyEcl_GetIntOperand(
    ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t value, int32_t n);
float EnemyEcl_GetFloatOperand(
    ECL_SCRIPT *script, const ECL_INSTR *instr, float value, int32_t n);

// Returns the storage of variable argument n, in the frame or the host.
// Callers access it with memcpy, since it may be unaligned.
void *EnemyEcl_GetIntVar(ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t n);
void *EnemyEcl_GetFloatVar(
    ECL_SCRIPT *script, const ECL_INSTR *instr, int32_t n);

// Pushes a value with its type tag, or a bare word. Does nothing when the
// stack is full.
void EnemyEcl_StackPushInt(ECL_VM *vm, int32_t value);
void EnemyEcl_StackPushFloat(ECL_VM *vm, float value);
void EnemyEcl_StackPushWord(ECL_VM *vm, int32_t value);

// Pops a value into out, converting one tagged as the other type. Leaves
// out as it was when the stack is empty. StackPopWord pops a bare word and
// returns false when there is none.
void EnemyEcl_StackPopInt(ECL_VM *vm, int32_t *out);
void EnemyEcl_StackPopFloat(ECL_VM *vm, float *out);
bool EnemyEcl_StackPopWord(ECL_VM *vm, int32_t *out);
