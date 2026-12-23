#pragma once

#include "th10/enemy/ecl/file.h"

#include <stdint.h>

// Runs the subroutines of the loaded ECL files (ecl/file.h) on an enemy: a
// root VM and the child VMs it spawns, each with its own time, scratch
// stack and rank bit, and the handler of each opcode.

#define ECL_STACK_SIZE 0x1000

typedef struct ENEMY ENEMY;

// Holds a VM's scratch stack. STACK_ALLOC opens a frame, whose bytes the
// non-negative variable operands index from base; the word after the
// frame keeps the base it replaced. A call puts its arguments at the start
// of the new frame, after a record of the caller's time and instruction
// index plus 1, 0 for none. The arithmetic opcodes push and pop tagged
// values: a type word, 'i' or 'f' in its low byte, then the value.
typedef struct {
    uint8_t data[ECL_STACK_SIZE];
    int32_t sp;
    int32_t base;
} ECL_STACK;

// Holds a VM. An instruction runs once time has reached its own, and only
// when its rank_mask has the bit of rank.
typedef struct ECL_VM {
    float time;
    int32_t pc; // the instruction index, -1 once the VM has ended
    ECL_STACK stack;
    int32_t id; // the child id that the _CHILD opcodes look for; root -1
    int32_t state; // set by SET_CHILD_STATE
    uint8_t rank;
    bool paused; // set by PAUSE_CHILD, cleared by RESUME_CHILD
    struct ECL_VM *next; // the next child; the root's is the newest
} ECL_VM;

// Holds an enemy's VMs: the root, then its children on the root's list.
// active is the VM running, whose operands the handlers read.
typedef struct {
    ECL_VM root;
    ECL_VM *active;
} ECL_SCRIPT;

// Tells what a frame of an enemy's script asks of the enemy.
typedef enum {
    ECL_RUN_CONTINUE,
    ECL_RUN_DELETE,
} ECL_RUN;

// Tells the VM where it goes after an instruction.
typedef enum {
    ECL_STEP_NEXT,
    ECL_STEP_JUMP, // to the pc the handler set
    ECL_STEP_WAIT, // runs the instruction again next frame
    ECL_STEP_END, // the VM has ended
} ECL_STEP;

// Starts subroutine sub on the root VM of script at time 0, with an empty
// stack, no children and rank bit rank. A negative sub leaves the root
// ended.
void EnemyEcl_Start(ECL_SCRIPT *script, int32_t sub, uint8_t rank);

// Frees the children of script.
void EnemyEcl_FreeChildren(ECL_SCRIPT *script);

// Runs a frame of the script of enemy: the root VM, then each child from
// the newest. Each runs its instructions that are due and then adds the
// game speed to its time; a child spawned this frame first runs in the
// next. A child that ends is freed. An opcode without a handler fails the
// run. Returns ECL_RUN_DELETE once the root has ended.
ECL_RUN EnemyEcl_RunEnemy(ENEMY *enemy);

// Calls subroutine instr->target in vm at time 0, as CALL does on the
// active VM of enemy itself and SPAWN_CHILD and SPAWN_CHILD_ID on a new
// child. The
// arguments of instr follow its name and skip more words: each is a
// record word, its source type ('i', or 'f' or 'g' for a float) in byte 0
// and the type it takes in byte 1, then the operand, which the active VM
// reads. They go to the start of the callee's frame. A VM with an empty
// stack saves nothing to return to, so that its return ends it.
void EnemyEcl_Call(ENEMY *enemy, ECL_VM *vm, ECL_INSTR *instr, int32_t skip);

// Declares the handler of each opcode of ECL_OPS (ecl/file.h), which runs
// instr on vm, the active VM of enemy.
#define ECL_HANDLER_DECLARE(name, value, handler, name_word)                   \
    ECL_STEP EnemyEcl_##handler(ENEMY *enemy, ECL_VM *vm, ECL_INSTR *instr);
ECL_OPS(ECL_HANDLER_DECLARE)
#undef ECL_HANDLER_DECLARE
