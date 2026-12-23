#include "th10/enemy/ecl/vm.h"

#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/session.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <string.h>

#define M_TYPE_FLOAT 'f'
#define M_TYPE_FLOAT_ALT 'g'

typedef ECL_STEP (*M_HANDLER)(ENEMY *enemy, ECL_VM *vm, ECL_INSTR *instr);

static const M_HANDLER m_Handlers[ECL_OP_COUNT] = {
#define M_ENTRY(name, value, handler, name_word)                               \
    [ECL_OP_##name] = EnemyEcl_##handler,
    ECL_OPS(M_ENTRY)
#undef M_ENTRY
};

static uint32_t M_Wrap(const int64_t value)
{
    return (uint32_t)value;
}

// Returns the word of the stack of vm at offset.
static int32_t *M_StackWord(ECL_VM *const vm, const int32_t offset)
{
    ASSERT(offset >= 0 && offset + 4 <= ECL_STACK_SIZE);
    return (int32_t *)&vm->stack.data[offset];
}

// Returns the VM of script whose id is id, the root's included, or nullptr.
static ECL_VM *M_FindChild(ECL_SCRIPT *const script, const int32_t id)
{
    for (ECL_VM *vm = &script->root; vm != nullptr; vm = vm->next) {
        if (vm->id == id) {
            return vm;
        }
    }
    return nullptr;
}

// Returns the VM of the child that operand 0 of instr names, or nullptr.
static ECL_VM *M_ChildArg(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    return M_FindChild(&enemy->script, EnemyEcl_GetIntArg(enemy, instr, 0));
}

// Leaves the frame open on the stack: back to its base, with the base it
// replaced.
static void M_PopFrame(ECL_STACK *const stack)
{
    const int32_t base = stack->base;
    if (stack->sp - 4 >= 0) {
        stack->sp -= 4;
        memcpy(&stack->base, &stack->data[stack->sp], 4);
    }
    stack->sp = base;
}

// Calls with the arguments read from the active VM after skip words and
// the name: a child gets the active VM's rank.
static void M_SpawnChild(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t id,
    const int32_t skip)
{
    ECL_SCRIPT *const script = &enemy->script;
    ECL_VM *const child = Mem_AllocZ(sizeof(*child));
    child->id = id;
    child->pc = -1;
    child->rank = script->active->rank;
    child->next = script->root.next;
    script->root.next = child;
    EnemyEcl_Call(enemy, child, instr, skip);
}

ECL_STEP EnemyEcl_Nop(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Delete(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    return ECL_STEP_END;
}

// Leaves the frame. On an empty stack, or back at a record of no caller,
// the VM ends; else it goes back to the caller's time and on after its
// call.
ECL_STEP EnemyEcl_Return(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    M_PopFrame(&vm->stack);
    if (vm->stack.sp == 0) {
        return ECL_STEP_END;
    }
    int32_t pc = 0;
    EnemyEcl_StackPopWord(vm, &pc);
    int32_t time = 0;
    memcpy(&time, &vm->time, sizeof(time));
    EnemyEcl_StackPopWord(vm, &time);
    memcpy(&vm->time, &time, sizeof(time));
    if (pc == 0) {
        return ECL_STEP_END;
    }
    vm->pc = pc - 1;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_CallSub(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    EnemyEcl_Call(enemy, vm, instr, 0);
    return ECL_STEP_JUMP;
}

// Jumps to the target at the time of word 1; JUMP_ZERO and JUMP_NOT_ZERO
// first pop the condition.
ECL_STEP EnemyEcl_Jump(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    vm->time = (float)instr->args[1].i;
    vm->pc = instr->target;
    return ECL_STEP_JUMP;
}

ECL_STEP EnemyEcl_JumpIf(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    int32_t condition = 0;
    EnemyEcl_StackPopInt(vm, &condition);
    if ((condition != 0) != (instr->opcode == ECL_OP_JUMP_NOT_ZERO)) {
        return ECL_STEP_NEXT;
    }
    return EnemyEcl_Jump(enemy, vm, instr);
}

// Spawns a child: SPAWN_CHILD with id -1, SPAWN_CHILD_ID with the id after
// the name, operand 1.
ECL_STEP EnemyEcl_SpawnChild(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    if (instr->opcode == ECL_OP_SPAWN_CHILD) {
        M_SpawnChild(enemy, instr, -1, 0);
        return ECL_STEP_NEXT;
    }
    const int32_t word = instr->args[0].i / 4 + 1;
    ASSERT(word < instr->word_count);
    const int32_t id =
        EnemyEcl_GetIntOperand(enemy, instr, instr->args[word].i, 1);
    M_SpawnChild(enemy, instr, id, 1);
    return ECL_STEP_NEXT;
}

// Ends the child, which is freed when it next runs.
ECL_STEP EnemyEcl_KillChild(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ECL_VM *const child = M_ChildArg(enemy, instr);
    if (child != nullptr) {
        // A VM that ends itself would go on running.
        ASSERT(child != vm);
        child->pc = -1;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PauseChild(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ECL_VM *const child = M_ChildArg(enemy, instr);
    if (child != nullptr) {
        child->paused = instr->opcode == ECL_OP_PAUSE_CHILD;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetChildState(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ECL_VM *const child = M_ChildArg(enemy, instr);
    if (child != nullptr) {
        child->state = EnemyEcl_GetIntArg(enemy, instr, 1);
    }
    return ECL_STEP_NEXT;
}

// Ends every child, the running one too, which goes on to its next
// instruction.
ECL_STEP EnemyEcl_KillChildren(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    for (ECL_VM *child = enemy->script.root.next; child != nullptr;
         child = child->next) {
        child->pc = -1;
    }
    // A child that ends itself would go on running.
    ASSERT(vm == &enemy->script.root);
    return ECL_STEP_NEXT;
}

// Reads the operands that a %d or %f of the format names, and prints
// nothing.
ECL_STEP EnemyEcl_DebugPrint(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t length = instr->args[0].i;
    const int32_t bytes = (instr->word_count - 1) * 4;
    const char *const text = (const char *)&instr->args[1];
    int32_t n = 0;
    for (int32_t at = 0; at + 1 < bytes && text[at] != '\0'; at++) {
        if (text[at] != '%') {
            continue;
        }
        const char spec = text[++at];
        if (spec != 'd' && spec != 'f') {
            continue;
        }
        const int32_t word = length / 4 + 1 + n * 2;
        ASSERT(word + 1 < instr->word_count);
        const char type = (char)(instr->args[word].i & 0xff);
        n++;
        if (type == M_TYPE_FLOAT || type == M_TYPE_FLOAT_ALT) {
            EnemyEcl_GetFloatOperand(enemy, instr, instr->args[word + 1].f, n);
        } else {
            EnemyEcl_GetIntOperand(enemy, instr, instr->args[word + 1].i, n);
        }
    }
    return ECL_STEP_NEXT;
}

// Opens a frame of operand 0 bytes, unless the stack has no room for it.
ECL_STEP EnemyEcl_StackAlloc(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    ECL_STACK *const stack = &vm->stack;
    const int32_t size = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t old = stack->sp;
    const int32_t next = (int32_t)M_Wrap((int64_t)old + size);
    if (next >= ECL_STACK_SIZE) {
        return ECL_STEP_NEXT;
    }
    ASSERT(next >= 0);
    stack->sp = next;
    if (next + 4 < ECL_STACK_SIZE) {
        *M_StackWord(vm, next) = stack->base;
        stack->sp += 4;
    }
    stack->base = old;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StackFree(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    M_PopFrame(&vm->stack);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PushInt(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    EnemyEcl_StackPushInt(vm, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PopInt(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    EnemyEcl_StackPopInt(vm, EnemyEcl_GetIntVar(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PushFloat(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    EnemyEcl_StackPushFloat(vm, EnemyEcl_GetFloatArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PopFloat(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    EnemyEcl_StackPopFloat(vm, EnemyEcl_GetFloatVar(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_BinaryInt(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    int32_t b = 0;
    EnemyEcl_StackPopInt(vm, &b);
    int32_t a = 0;
    EnemyEcl_StackPopInt(vm, &a);
    int32_t result = 0;
    switch (instr->opcode) {
    case ECL_OP_ADD_INT:
        result = (int32_t)M_Wrap((int64_t)a + b);
        break;
    case ECL_OP_SUB_INT:
        result = (int32_t)M_Wrap((int64_t)a - b);
        break;
    case ECL_OP_MUL_INT:
        result = (int32_t)M_Wrap((int64_t)a * b);
        break;
    case ECL_OP_DIV_INT:
        // The division would fault on these.
        ASSERT(b != 0 && !(a == INT32_MIN && b == -1));
        result = a / b;
        break;
    case ECL_OP_MOD_INT:
        ASSERT(b != 0 && !(a == INT32_MIN && b == -1));
        result = a % b;
        break;
    case ECL_OP_EQUAL_INT:
        result = a == b;
        break;
    case ECL_OP_NOT_EQUAL_INT:
        result = a != b;
        break;
    case ECL_OP_LESS_INT:
        result = a < b;
        break;
    case ECL_OP_LESS_EQUAL_INT:
        result = a <= b;
        break;
    case ECL_OP_GREATER_INT:
        result = a > b;
        break;
    case ECL_OP_GREATER_EQUAL_INT:
        result = a >= b;
        break;
    case ECL_OP_OR:
        result = a != 0 || b != 0;
        break;
    case ECL_OP_AND:
        result = a != 0 && b != 0;
        break;
    case ECL_OP_BIT_XOR:
        result = a ^ b;
        break;
    case ECL_OP_BIT_OR:
        result = a | b;
        break;
    default:
        result = a & b;
        break;
    }
    EnemyEcl_StackPushInt(vm, result);
    return ECL_STEP_NEXT;
}

// Pushes a float for the arithmetic and an int for the comparisons.
ECL_STEP EnemyEcl_BinaryFloat(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    float b = 0.0f;
    EnemyEcl_StackPopFloat(vm, &b);
    float a = 0.0f;
    EnemyEcl_StackPopFloat(vm, &a);
    switch (instr->opcode) {
    case ECL_OP_ADD_FLOAT:
        EnemyEcl_StackPushFloat(vm, a + b);
        break;
    case ECL_OP_SUB_FLOAT:
        EnemyEcl_StackPushFloat(vm, a - b);
        break;
    case ECL_OP_MUL_FLOAT:
        EnemyEcl_StackPushFloat(vm, a * b);
        break;
    case ECL_OP_DIV_FLOAT:
        EnemyEcl_StackPushFloat(vm, a / b);
        break;
    case ECL_OP_EQUAL_FLOAT:
        EnemyEcl_StackPushInt(vm, a == b);
        break;
    case ECL_OP_NOT_EQUAL_FLOAT:
        EnemyEcl_StackPushInt(vm, a != b);
        break;
    case ECL_OP_LESS_FLOAT:
        EnemyEcl_StackPushInt(vm, a < b);
        break;
    case ECL_OP_LESS_EQUAL_FLOAT:
        EnemyEcl_StackPushInt(vm, a <= b);
        break;
    case ECL_OP_GREATER_FLOAT:
        EnemyEcl_StackPushInt(vm, a > b);
        break;
    default:
        EnemyEcl_StackPushInt(vm, a >= b);
        break;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_UnaryInt(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    int32_t value = 0;
    EnemyEcl_StackPopInt(vm, &value);
    if (instr->opcode == ECL_OP_NOT_INT) {
        EnemyEcl_StackPushInt(vm, value == 0);
    } else {
        EnemyEcl_StackPushInt(vm, (int32_t)M_Wrap(-(int64_t)value));
    }
    return ECL_STEP_NEXT;
}

// NOT_FLOAT pushes an int. NEGATE_FLOAT negates the float's word as an
// int, which does not give the float's negation.
ECL_STEP EnemyEcl_UnaryFloat(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    float value = 0.0f;
    EnemyEcl_StackPopFloat(vm, &value);
    switch (instr->opcode) {
    case ECL_OP_NOT_FLOAT:
        EnemyEcl_StackPushInt(vm, value == 0.0f);
        break;
    case ECL_OP_SIN:
        EnemyEcl_StackPushFloat(vm, X87_Sin(value));
        break;
    case ECL_OP_COS:
        EnemyEcl_StackPushFloat(vm, X87_Cos(value));
        break;
    default: {
        int32_t word = 0;
        memcpy(&word, &value, sizeof(word));
        word = (int32_t)M_Wrap(-(int64_t)word);
        memcpy(&value, &word, sizeof(value));
        EnemyEcl_StackPushFloat(vm, value);
        break;
    }
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Decrement(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t value = EnemyEcl_GetIntArg(enemy, instr, 0);
    *EnemyEcl_GetIntVar(enemy, instr, 0) = (int32_t)M_Wrap((int64_t)value - 1);
    EnemyEcl_StackPushInt(vm, value);
    return ECL_STEP_NEXT;
}

// Sets variables 0 and 1 to the point at angle operand 2 and radius 3.
ECL_STEP EnemyEcl_Polar(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const float radius = EnemyEcl_GetFloatArg(enemy, instr, 3);
    const float angle =
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(angle, radius, &x, &y);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = x;
    *EnemyEcl_GetFloatVar(enemy, instr, 1) = y;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_NormalizeAngle(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    float *const out = EnemyEcl_GetFloatVar(enemy, instr, 0);
    *out = Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 0), 0.0f);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Wait(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    vm->time -= (float)EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

// Waits as ECL_OP_WAIT does, for the operand of the difficulty: 0 to 3,
// Lunatic's for Extra.
ECL_STEP EnemyEcl_WaitByDifficulty(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t operand = MIN(g_Session->run.difficulty, DIFFICULTY_LUNATIC);
    vm->time -= (float)EnemyEcl_GetIntArg(enemy, instr, operand);
    return ECL_STEP_NEXT;
}

// Sets variable 0 to the squared length of operands 1 and 2.
ECL_STEP EnemyEcl_LengthSquared(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 2);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = y * y + x * x;
    return ECL_STEP_NEXT;
}

// Sets variable 0 to the angle from point 0-1 to point 2-3.
ECL_STEP EnemyEcl_Angle(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const float x2 = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float x = x2 - EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float y3 = EnemyEcl_GetFloatArg(enemy, instr, 3);
    const float y = y3 - EnemyEcl_GetFloatArg(enemy, instr, 1);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) = X87_Atan2(y, x);
    return ECL_STEP_NEXT;
}

void EnemyEcl_Call(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr,
    const int32_t skip)
{
    ECL_SCRIPT *const script = &enemy->script;
    ECL_VM *const source = script->active;
    ECL_STACK *const stack = &vm->stack;
    const int32_t old = stack->sp;
    int32_t at = old + 8;
    if (old == 0) {
        EnemyEcl_StackPushWord(vm, 0);
        at = 12;
    }
    // The record of argument n is at word n * 2 - 1 after the name, the
    // skipped words and their operands.
    int32_t word = instr->args[0].i / 4 + 1 + skip;
    for (int32_t n = skip + 1; n < instr->arg_count; n++, word += 2, at += 4) {
        ASSERT(word + 1 < instr->word_count);
        const char from = (char)(instr->args[word].i & 0xff);
        const char to = (char)((instr->args[word].i >> 8) & 0xff);
        ECL_ARG value;
        if (from == M_TYPE_FLOAT || from == M_TYPE_FLOAT_ALT) {
            const float f = EnemyEcl_GetFloatOperand(
                enemy, instr, instr->args[word + 1].f, n);
            if (to == M_TYPE_FLOAT) {
                value.f = f;
            } else {
                value.i = X87_Ftol(f);
            }
        } else {
            const int32_t i = EnemyEcl_GetIntOperand(
                enemy, instr, instr->args[word + 1].i, n);
            if (to == M_TYPE_FLOAT) {
                value.f = (float)i;
            } else {
                value.i = i;
            }
        }
        memcpy(M_StackWord(vm, at), &value, sizeof(value));
    }
    if (old != 0) {
        // Takes the base word below the frame from the top of the stack,
        // which the operands may have popped.
        int32_t base = 0;
        EnemyEcl_StackPopWord(vm, &base);
        stack->sp = old;
        *M_StackWord(vm, old - 4) = base;
        int32_t time = 0;
        memcpy(&time, &source->time, sizeof(time));
        EnemyEcl_StackPushWord(vm, time);
        EnemyEcl_StackPushWord(vm, source->pc + 1);
    } else {
        stack->sp = 4;
        EnemyEcl_StackPushWord(vm, 0);
        EnemyEcl_StackPushWord(vm, 0);
    }
    ASSERT(instr->target >= 0);
    vm->pc = EnemyEcl_GetSub(instr->target)->first;
    vm->time = 0.0f;
}

void EnemyEcl_Start(
    ECL_SCRIPT *const script, const int32_t sub, const uint8_t rank)
{
    script->root = (ECL_VM) {
        .pc = sub < 0 ? -1 : EnemyEcl_GetSub(sub)->first,
        .id = -1,
        .rank = rank,
    };
    script->active = &script->root;
}

void EnemyEcl_FreeChildren(ECL_SCRIPT *const script)
{
    ECL_VM *child = script->root.next;
    while (child != nullptr) {
        ECL_VM *const next = child->next;
        Mem_Free(child);
        child = next;
    }
    script->root.next = nullptr;
}

// Runs the instructions of vm that are due. Returns false once vm ends.
static bool M_RunVm(ENEMY *const enemy, ECL_VM *const vm, const float speed)
{
    if (vm->pc < 0) {
        return false;
    }
    while (true) {
        ECL_INSTR *const instr = EnemyEcl_GetInstr(vm->pc);
        if ((float)instr->time > vm->time) {
            break;
        }
        ECL_STEP step = ECL_STEP_NEXT;
        if (instr->rank_mask & vm->rank) {
            const M_HANDLER handler = m_Handlers[instr->opcode];
            if (handler == nullptr) {
                LOG_FATAL("ECL opcode %d has no handler", instr->opcode);
            }
            step = handler(enemy, vm, instr);
        }
        switch (step) {
        case ECL_STEP_NEXT:
            vm->pc++;
            break;
        case ECL_STEP_JUMP:
            break;
        case ECL_STEP_WAIT:
            return true;
        case ECL_STEP_END:
            vm->pc = -1;
            return false;
        }
    }
    vm->time += speed;
    return true;
}

ECL_RUN EnemyEcl_RunEnemy(ENEMY *const enemy)
{
    ECL_SCRIPT *const script = &enemy->script;
    const float speed = GameTime_GetSpeed();
    ECL_VM *const first = script->root.next;
    script->active = &script->root;
    if (!M_RunVm(enemy, &script->root, speed)) {
        return ECL_RUN_DELETE;
    }
    for (ECL_VM *vm = first; vm != nullptr;) {
        ECL_VM *const next = vm->next;
        script->active = vm;
        if (!M_RunVm(enemy, vm, speed)) {
            // A child spawned this frame went before vm.
            ECL_VM *before = &script->root;
            while (before->next != vm) {
                before = before->next;
            }
            before->next = next;
            Mem_Free(vm);
        }
        vm = next;
    }
    script->active = &script->root;
    return ECL_RUN_CONTINUE;
}
