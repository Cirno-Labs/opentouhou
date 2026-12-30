#include "th11/enemy/ecl/vm.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <string.h>

#define M_TYPE_FLOAT 'f'
#define M_TYPE_FLOAT_ALT 'g'

typedef enum { M_FLOW_NEXT, M_FLOW_JUMP, M_FLOW_END } M_FLOW;

static bool M_IsVar(const ECL_INSTR *const instr, const int32_t n)
{
    return (instr->param_mask & (1u << ((uint32_t)n & 31))) != 0;
}

static void *M_FrameWord(ECL_SCRIPT *const script, const int32_t offset)
{
    const int64_t at = (int64_t)script->active->stack.base + offset;
    ASSERT(at >= 0 && at + 4 <= ECL_STACK_SIZE);
    return &script->active->stack.data[at];
}

static void M_PushTagged(ECL_VM *const vm, const char type, const void *value)
{
    ECL_STACK *const stack = &vm->stack;
    ASSERT(stack->sp >= 0 && stack->sp <= ECL_STACK_SIZE);
    if (stack->sp + 4 >= ECL_STACK_SIZE) {
        return;
    }
    ASSERT(stack->sp + 8 <= ECL_STACK_SIZE);
    stack->data[stack->sp] = (uint8_t)type;
    stack->sp += 4;
    memcpy(&stack->data[stack->sp], value, 4);
    stack->sp += 4;
}

static void M_PopTagged(ECL_VM *const vm, const char requested, void *const out)
{
    ECL_STACK *const stack = &vm->stack;
    ASSERT(stack->sp >= 0 && stack->sp <= ECL_STACK_SIZE);
    if (stack->sp < 4) {
        return;
    }
    stack->sp -= 4;
    memmove(out, &stack->data[stack->sp], 4);
    ASSERT(stack->sp >= 4);
    stack->sp -= 4;
    const char type = (char)stack->data[stack->sp];
    if (type == 'f' && requested == 'i') {
        float value;
        memcpy(&value, out, 4);
        const int32_t converted = X87_Ftol(value);
        memcpy(out, &converted, 4);
    } else if (type == 'i' && requested == 'f') {
        int32_t value;
        memcpy(&value, out, 4);
        const float converted = (float)value;
        memcpy(out, &converted, 4);
    }
}

static uint32_t M_Wrap(const int64_t value)
{
    return (uint32_t)value;
}

static void *M_StackWord(ECL_VM *const vm, const int32_t offset)
{
    ASSERT(offset >= 0 && (int64_t)offset + 4 <= ECL_STACK_SIZE);
    return &vm->stack.data[offset];
}

static ECL_VM *M_FindChild(ECL_SCRIPT *const script, const int32_t id)
{
    for (ECL_VM *vm = &script->root; vm != nullptr; vm = vm->next) {
        if (vm->id == id) {
            return vm;
        }
    }
    return nullptr;
}

static ECL_VM *M_ChildArg(
    ECL_SCRIPT *const script, const ECL_INSTR *const instr)
{
    return M_FindChild(script, EnemyEcl_GetIntArg(script, instr, 0));
}

static void M_PopFrame(ECL_STACK *const stack)
{
    const int32_t base = stack->base;
    ASSERT(stack->sp >= 0 && stack->sp <= ECL_STACK_SIZE);
    ASSERT(base >= 0 && base <= ECL_STACK_SIZE);
    if (stack->sp - 4 >= 0) {
        stack->sp -= 4;
        memcpy(&stack->base, &stack->data[stack->sp], 4);
    }
    stack->sp = base;
}

static void M_StartChild(
    ECL_SCRIPT *const script, const ECL_INSTR *const instr, const int32_t id,
    const int32_t skip)
{
    ECL_VM *const child = Mem_AllocZ(sizeof(*child));
    child->id = id;
    child->pc = -1;
    child->rank = script->active->rank;
    child->next = script->root.next;
    script->root.next = child;
    EnemyEcl_Call(script, child, instr, skip);
}

static M_FLOW M_Nop(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    return M_FLOW_NEXT;
}

static M_FLOW M_Delete(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    return M_FLOW_END;
}

static M_FLOW M_Return(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    M_PopFrame(&vm->stack);
    if (vm->stack.sp == 0) {
        return M_FLOW_END;
    }
    int32_t pc = 0;
    EnemyEcl_StackPopWord(vm, &pc);
    int32_t time = 0;
    memcpy(&time, &vm->time, sizeof(time));
    EnemyEcl_StackPopWord(vm, &time);
    memcpy(&vm->time, &time, sizeof(time));
    if (pc == 0) {
        return M_FLOW_END;
    }
    vm->pc = pc - 1;
    return M_FLOW_NEXT;
}

static M_FLOW M_CallSub(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    EnemyEcl_Call(script, vm, instr, 0);
    return vm->pc < 0 ? M_FLOW_END : M_FLOW_JUMP;
}

static M_FLOW M_Jump(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    vm->time = (float)instr->args[1].i;
    vm->pc = instr->target;
    return M_FLOW_JUMP;
}

static M_FLOW M_JumpIf(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ASSERT(vm->stack.sp >= 8);
    int32_t condition = 0;
    EnemyEcl_StackPopInt(vm, &condition);
    if ((condition != 0) != (instr->opcode == ECL_OP_JUMP_NOT_ZERO)) {
        return M_FLOW_NEXT;
    }
    return M_Jump(script, vm, instr);
}

static M_FLOW M_SpawnChild(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    if (instr->opcode == ECL_OP_SPAWN_CHILD) {
        M_StartChild(script, instr, -1, 0);
        return M_FLOW_NEXT;
    }
    ASSERT(instr->word_count > 0);
    const int32_t word = (int32_t)(((uint32_t)instr->args[0].i + 4u) / 4u);
    ASSERT(word < instr->word_count);
    const int32_t id =
        EnemyEcl_GetIntOperand(script, instr, instr->args[word].i, 1);
    M_StartChild(script, instr, id, 1);
    return M_FLOW_NEXT;
}

static M_FLOW M_KillChild(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ECL_VM *const child = M_ChildArg(script, instr);
    if (child != nullptr) {
        child->pc = -1;
    }
    return M_FLOW_NEXT;
}

static M_FLOW M_PauseChild(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ECL_VM *const child = M_ChildArg(script, instr);
    if (child != nullptr) {
        child->flag = instr->opcode == ECL_OP_PAUSE_CHILD;
    }
    return M_FLOW_NEXT;
}

static M_FLOW M_SetChildState(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ECL_VM *const child = M_ChildArg(script, instr);
    if (child != nullptr) {
        child->state = EnemyEcl_GetIntArg(script, instr, 1);
    }
    return M_FLOW_NEXT;
}

static M_FLOW M_KillChildren(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    for (ECL_VM *child = script->root.next; child != nullptr;
         child = child->next) {
        child->pc = -1;
    }
    return M_FLOW_NEXT;
}

static M_FLOW M_DebugPrint(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ASSERT(instr->word_count > 0);
    const int32_t length = instr->args[0].i;
    ASSERT(
        length >= 0 && length % 4 == 0
        && length <= (instr->word_count - 1) * 4);
    const int32_t bytes = (instr->word_count - 1) * 4;
    const char *const text = (const char *)&instr->args[1];
    ASSERT(length > 0 && memchr(text, '\0', (size_t)length) != nullptr);
    int32_t n = 0;
    for (int32_t at = 0; at + 1 < bytes && text[at] != '\0'; at++) {
        if (text[at] != '%') {
            continue;
        }
        const char spec = text[++at];
        ASSERT(spec != '\0');
        if (spec != 'd' && spec != 'f') {
            continue;
        }
        const int32_t word = length / 4 + 1 + n * 2;
        ASSERT(word >= 0 && word + 1 < instr->word_count);
        const char type = (char)(instr->args[word].i & 0xff);
        n++;
        if (type == M_TYPE_FLOAT || type == M_TYPE_FLOAT_ALT) {
            EnemyEcl_GetFloatOperand(script, instr, instr->args[word + 1].f, n);
        } else {
            EnemyEcl_GetIntOperand(script, instr, instr->args[word + 1].i, n);
        }
    }
    return M_FLOW_NEXT;
}

static M_FLOW M_StackAlloc(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ECL_STACK *const stack = &vm->stack;
    const int32_t size = EnemyEcl_GetIntArg(script, instr, 0);
    const int32_t old = stack->sp;
    const int32_t next = (int32_t)M_Wrap((int64_t)old + size);
    if (next >= ECL_STACK_SIZE) {
        return M_FLOW_NEXT;
    }
    ASSERT(next >= 0);
    stack->sp = next;
    if (next + 4 < ECL_STACK_SIZE) {
        memcpy(M_StackWord(vm, next), &stack->base, 4);
        stack->sp += 4;
    }
    stack->base = old;
    return M_FLOW_NEXT;
}

static M_FLOW M_StackFree(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    M_PopFrame(&vm->stack);
    return M_FLOW_NEXT;
}

static M_FLOW M_PushInt(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    EnemyEcl_StackPushInt(vm, EnemyEcl_GetIntArg(script, instr, 0));
    return M_FLOW_NEXT;
}

static M_FLOW M_PopInt(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    M_PopTagged(vm, 'i', EnemyEcl_GetIntVar(script, instr, 0));
    return M_FLOW_NEXT;
}

static M_FLOW M_PushFloat(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    EnemyEcl_StackPushFloat(vm, EnemyEcl_GetFloatArg(script, instr, 0));
    return M_FLOW_NEXT;
}

static M_FLOW M_PopFloat(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    M_PopTagged(vm, 'f', EnemyEcl_GetFloatVar(script, instr, 0));
    return M_FLOW_NEXT;
}

static M_FLOW M_BinaryInt(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ASSERT(vm->stack.sp >= 8);
    int32_t b = 0;
    EnemyEcl_StackPopInt(vm, &b);
    ASSERT(vm->stack.sp >= 8);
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
    return M_FLOW_NEXT;
}

static M_FLOW M_BinaryFloat(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ASSERT(vm->stack.sp >= 8);
    float b = 0.0f;
    EnemyEcl_StackPopFloat(vm, &b);
    ASSERT(vm->stack.sp >= 8);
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
    return M_FLOW_NEXT;
}

static M_FLOW M_UnaryInt(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ASSERT(vm->stack.sp >= 8);
    int32_t value = 0;
    EnemyEcl_StackPopInt(vm, &value);
    if (instr->opcode == ECL_OP_NOT_INT) {
        EnemyEcl_StackPushInt(vm, value == 0);
    } else {
        EnemyEcl_StackPushInt(vm, (int32_t)M_Wrap(-(int64_t)value));
    }
    return M_FLOW_NEXT;
}

static M_FLOW M_UnaryFloat(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    ASSERT(vm->stack.sp >= 8);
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
    case ECL_OP_SQRT:
        EnemyEcl_StackPushFloat(vm, X87_Sqrt(value));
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
    return M_FLOW_NEXT;
}

static M_FLOW M_Decrement(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    const int32_t value = EnemyEcl_GetIntArg(script, instr, 0);
    const int32_t decremented = (int32_t)M_Wrap((int64_t)value - 1);
    memcpy(EnemyEcl_GetIntVar(script, instr, 0), &decremented, 4);
    EnemyEcl_StackPushInt(vm, value);
    return M_FLOW_NEXT;
}

static float M_Normalize(const float value)
{
    // Preserve signed zero without the offset addition of the shared helper.
    return value == 0.0f ? value : Angle_AddNormalizeWide(value, 0.0f);
}

static M_FLOW M_Polar(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    const float radius = EnemyEcl_GetFloatArg(script, instr, 3);
    const float angle = M_Normalize(EnemyEcl_GetFloatArg(script, instr, 2));
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(angle, radius, &x, &y);
    memcpy(EnemyEcl_GetFloatVar(script, instr, 0), &x, 4);
    memcpy(EnemyEcl_GetFloatVar(script, instr, 1), &y, 4);
    return M_FLOW_NEXT;
}

static M_FLOW M_NormalizeAngle(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    const float value = M_Normalize(EnemyEcl_GetFloatArg(script, instr, 0));
    memcpy(EnemyEcl_GetFloatVar(script, instr, 0), &value, 4);
    return M_FLOW_NEXT;
}

static M_FLOW M_Wait(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    const double previous = vm->time;
    const int32_t amount = EnemyEcl_GetIntArg(script, instr, 0);
    vm->time = (float)(previous - amount);
    return M_FLOW_NEXT;
}

static M_FLOW M_LengthSquared(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    const float x = EnemyEcl_GetFloatArg(script, instr, 1);
    const float y = EnemyEcl_GetFloatArg(script, instr, 2);
    void *const destination = EnemyEcl_GetFloatVar(script, instr, 0);
    const float value = x * x + y * y;
    memcpy(destination, &value, 4);
    return M_FLOW_NEXT;
}

static M_FLOW M_Angle(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr)
{
    const double end_x = EnemyEcl_GetFloatArg(script, instr, 2);
    const double end_y = EnemyEcl_GetFloatArg(script, instr, 3);
    const float x = (float)(end_x - EnemyEcl_GetFloatArg(script, instr, 0));
    const float y = (float)(end_y - EnemyEcl_GetFloatArg(script, instr, 1));
    const float value = X87_Atan2(y, x);
    memcpy(EnemyEcl_GetFloatVar(script, instr, 0), &value, 4);
    return M_FLOW_NEXT;
}

static ECL_STEP M_BaseExecute(
    void *const context, ECL_SCRIPT *const script, const ECL_INSTR *const instr)
{
    return ECL_STEP_NEXT;
}

static int32_t M_BaseReadInt(void *const context, const int32_t reference)
{
    return 0;
}

static int32_t *M_BaseIntPointer(void *const context, const int32_t reference)
{
    return nullptr;
}

static float M_BaseReadFloat(void *const context, const int32_t reference)
{
    return 0.0f;
}

static float *M_BaseFloatPointer(void *const context, const int32_t reference)
{
    return nullptr;
}

const ECL_HOST g_EclBaseHost = {
    .execute = M_BaseExecute,
    .read_int = M_BaseReadInt,
    .int_pointer = M_BaseIntPointer,
    .read_float = M_BaseReadFloat,
    .float_pointer = M_BaseFloatPointer,
};

static bool M_RunVm(
    ECL_SCRIPT *const script, ECL_VM *const vm, const float delta)
{
    if (vm->pc < 0) {
        return false;
    }
    while (true) {
        const ECL_INSTR *const instr = EnemyEcl_GetInstr(vm->pc);
        if (!((double)instr->time <= vm->time)) {
            break;
        }
        M_FLOW flow = M_FLOW_NEXT;
        if ((instr->rank_mask & vm->rank) != 0) {
            switch (instr->opcode) {
            case ECL_OP_NOP:
                flow = M_Nop(script, vm, instr);
                break;
            case ECL_OP_DELETE:
                flow = M_Delete(script, vm, instr);
                break;
            case ECL_OP_RETURN:
                flow = M_Return(script, vm, instr);
                break;
            case ECL_OP_CALL:
                flow = M_CallSub(script, vm, instr);
                break;
            case ECL_OP_JUMP:
                flow = M_Jump(script, vm, instr);
                break;
            case ECL_OP_JUMP_ZERO:
                flow = M_JumpIf(script, vm, instr);
                break;
            case ECL_OP_JUMP_NOT_ZERO:
                flow = M_JumpIf(script, vm, instr);
                break;
            case ECL_OP_SPAWN_CHILD:
                flow = M_SpawnChild(script, vm, instr);
                break;
            case ECL_OP_SPAWN_CHILD_ID:
                flow = M_SpawnChild(script, vm, instr);
                break;
            case ECL_OP_KILL_CHILD:
                flow = M_KillChild(script, vm, instr);
                break;
            case ECL_OP_PAUSE_CHILD:
                flow = M_PauseChild(script, vm, instr);
                break;
            case ECL_OP_RESUME_CHILD:
                flow = M_PauseChild(script, vm, instr);
                break;
            case ECL_OP_SET_CHILD_STATE:
                flow = M_SetChildState(script, vm, instr);
                break;
            case ECL_OP_KILL_CHILDREN:
                flow = M_KillChildren(script, vm, instr);
                break;
            case ECL_OP_DEBUG_PRINT:
                flow = M_DebugPrint(script, vm, instr);
                break;
            case ECL_OP_STACK_ALLOC:
                flow = M_StackAlloc(script, vm, instr);
                break;
            case ECL_OP_STACK_FREE:
                flow = M_StackFree(script, vm, instr);
                break;
            case ECL_OP_PUSH_INT:
                flow = M_PushInt(script, vm, instr);
                break;
            case ECL_OP_POP_INT:
                flow = M_PopInt(script, vm, instr);
                break;
            case ECL_OP_PUSH_FLOAT:
                flow = M_PushFloat(script, vm, instr);
                break;
            case ECL_OP_POP_FLOAT:
                flow = M_PopFloat(script, vm, instr);
                break;
            case ECL_OP_ADD_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_ADD_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_SUB_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_SUB_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_MUL_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_MUL_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_DIV_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_DIV_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_MOD_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_EQUAL_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_EQUAL_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_NOT_EQUAL_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_NOT_EQUAL_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_LESS_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_LESS_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_LESS_EQUAL_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_LESS_EQUAL_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_GREATER_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_GREATER_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_GREATER_EQUAL_INT:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_GREATER_EQUAL_FLOAT:
                flow = M_BinaryFloat(script, vm, instr);
                break;
            case ECL_OP_NOT_INT:
                flow = M_UnaryInt(script, vm, instr);
                break;
            case ECL_OP_NOT_FLOAT:
                flow = M_UnaryFloat(script, vm, instr);
                break;
            case ECL_OP_OR:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_AND:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_BIT_XOR:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_BIT_OR:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_BIT_AND:
                flow = M_BinaryInt(script, vm, instr);
                break;
            case ECL_OP_DECREMENT:
                flow = M_Decrement(script, vm, instr);
                break;
            case ECL_OP_SIN:
                flow = M_UnaryFloat(script, vm, instr);
                break;
            case ECL_OP_COS:
                flow = M_UnaryFloat(script, vm, instr);
                break;
            case ECL_OP_POLAR:
                flow = M_Polar(script, vm, instr);
                break;
            case ECL_OP_NORMALIZE_ANGLE:
                flow = M_NormalizeAngle(script, vm, instr);
                break;
            case ECL_OP_WAIT:
                flow = M_Wait(script, vm, instr);
                break;
            case ECL_OP_NEGATE_INT:
                flow = M_UnaryInt(script, vm, instr);
                break;
            case ECL_OP_NEGATE_FLOAT:
                flow = M_UnaryFloat(script, vm, instr);
                break;
            case ECL_OP_LENGTH_SQUARED:
                flow = M_LengthSquared(script, vm, instr);
                break;
            case ECL_OP_ANGLE:
                flow = M_Angle(script, vm, instr);
                break;
            case ECL_OP_SQRT:
                flow = M_UnaryFloat(script, vm, instr);
                break;

            default:
                if (script->host->execute(script->host->context, script, instr)
                    == ECL_STEP_WAIT) {
                    return true;
                }
                break;
            }
        }
        if (flow == M_FLOW_END) {
            vm->pc = -1;
            return false;
        }
        if (flow == M_FLOW_NEXT) {
            // Native NEXT dereferences the VM's current instruction, including
            // host changes.
            ASSERT(vm->pc >= 0);
            vm->pc++;
        }
    }
    vm->time += delta;
    return true;
}

int32_t EnemyEcl_GetIntArg(
    ECL_SCRIPT *const script, const ECL_INSTR *const instr, const int32_t n)
{
    ASSERT(n >= 0 && n < instr->word_count);
    const int32_t value = instr->args[n].i;
    if (!M_IsVar(instr, n)) {
        return value;
    }
    if (value >= 0) {
        int32_t word = 0;
        memcpy(&word, M_FrameWord(script, value), sizeof(word));
        return word;
    }
    if (value != -1) {
        return script->host->read_int(script->host->context, value);
    }
    int32_t word = n;
    EnemyEcl_StackPopInt(script->active, &word);
    return word;
}

float EnemyEcl_GetFloatArg(
    ECL_SCRIPT *const script, const ECL_INSTR *const instr, const int32_t n)
{
    ASSERT(n >= 0 && n < instr->word_count);
    if (M_IsVar(instr, n) && instr->args[n].f == -1.0f) {
        ASSERT(script->active->stack.sp >= 8);
    }
    return EnemyEcl_GetFloatOperand(script, instr, instr->args[n].f, n);
}

int32_t EnemyEcl_GetIntOperand(
    ECL_SCRIPT *const script, const ECL_INSTR *const instr, int32_t value,
    const int32_t n)
{
    if (!M_IsVar(instr, n)) {
        return value;
    }
    if (value >= 0) {
        int32_t word = 0;
        memcpy(&word, M_FrameWord(script, value), sizeof(word));
        return word;
    }
    if (value != -1) {
        return script->host->read_int(script->host->context, value);
    }
    EnemyEcl_StackPopInt(script->active, &value);
    return value;
}

float EnemyEcl_GetFloatOperand(
    ECL_SCRIPT *const script, const ECL_INSTR *const instr, float value,
    const int32_t n)
{
    if (!M_IsVar(instr, n)) {
        return value;
    }
    if (value >= 0.0f) {
        float word = 0.0f;
        memcpy(&word, M_FrameWord(script, X87_Ftol(value)), sizeof(word));
        return word;
    }
    if (value != (float)-1) {
        return script->host->read_float(script->host->context, X87_Ftol(value));
    }
    EnemyEcl_StackPopFloat(script->active, &value);
    return value;
}

void *EnemyEcl_GetIntVar(
    ECL_SCRIPT *const script, const ECL_INSTR *const instr, const int32_t n)
{
    ASSERT(n >= 0 && n < instr->word_count && M_IsVar(instr, n));
    const int32_t value = instr->args[n].i;
    if (value >= 0) {
        return M_FrameWord(script, value);
    }
    int32_t *const out =
        script->host->int_pointer(script->host->context, value);
    ASSERT(out != nullptr);
    return out;
}

void *EnemyEcl_GetFloatVar(
    ECL_SCRIPT *const script, const ECL_INSTR *const instr, const int32_t n)
{
    ASSERT(n >= 0 && n < instr->word_count && M_IsVar(instr, n));
    const float value = instr->args[n].f;
    if (value >= 0.0f) {
        return M_FrameWord(script, X87_Ftol(value));
    }
    const int32_t var = X87_Ftol(value);
    float *const out = script->host->float_pointer(script->host->context, var);
    ASSERT(out != nullptr);
    return out;
}

void EnemyEcl_StackPushInt(ECL_VM *const vm, const int32_t value)
{
    M_PushTagged(vm, 'i', &value);
}

void EnemyEcl_StackPushFloat(ECL_VM *const vm, const float value)
{
    M_PushTagged(vm, 'f', &value);
}

bool EnemyEcl_StackPopWord(ECL_VM *const vm, int32_t *const out)
{
    ECL_STACK *const stack = &vm->stack;
    ASSERT(stack->sp >= 0 && stack->sp <= ECL_STACK_SIZE);
    if (stack->sp - 4 < 0) {
        return false;
    }
    stack->sp -= 4;
    memmove(out, &stack->data[stack->sp], sizeof(*out));
    return true;
}

void EnemyEcl_StackPushWord(ECL_VM *const vm, const int32_t value)
{
    ECL_STACK *const stack = &vm->stack;
    ASSERT(stack->sp >= 0 && stack->sp <= ECL_STACK_SIZE);
    if (stack->sp + 4 >= ECL_STACK_SIZE) {
        return;
    }
    memcpy(&stack->data[stack->sp], &value, sizeof(value));
    stack->sp += 4;
}

void EnemyEcl_StackPopInt(ECL_VM *const vm, int32_t *const out)
{
    M_PopTagged(vm, 'i', out);
}

void EnemyEcl_StackPopFloat(ECL_VM *const vm, float *const out)
{
    M_PopTagged(vm, 'f', out);
}

void EnemyEcl_Call(
    ECL_SCRIPT *const script, ECL_VM *const vm, const ECL_INSTR *const instr,
    const int32_t skip)
{
    ECL_VM *const source = script->active;
    ECL_STACK *const stack = &vm->stack;
    const int32_t old = stack->sp;
    ASSERT(old >= 0 && old <= ECL_STACK_SIZE);
    int32_t at = old + 8;
    if (old == 0) {
        EnemyEcl_StackPushWord(vm, 0);
        at = 12;
    }
    ASSERT(instr->word_count > 0 && skip >= 0);
    int32_t word =
        (int32_t)(((uint32_t)instr->args[0].i + 4u + (uint32_t)skip * 4u) / 4u);
    for (int32_t n = skip + 1; n < instr->arg_count; n++, word += 2, at += 4) {
        ASSERT(word >= 0 && word + 1 < instr->word_count);
        const char from = (char)(instr->args[word].i & 0xff);
        const char to = (char)((instr->args[word].i >> 8) & 0xff);
        ECL_ARG value;
        if (from == M_TYPE_FLOAT || from == M_TYPE_FLOAT_ALT) {
            const float f = EnemyEcl_GetFloatOperand(
                script, instr, instr->args[word + 1].f, n);
            if (to == M_TYPE_FLOAT) {
                value.f = f;
            } else {
                value.i = X87_Ftol(f);
            }
        } else {
            const int32_t i = EnemyEcl_GetIntOperand(
                script, instr, instr->args[word + 1].i, n);
            if (to == M_TYPE_FLOAT) {
                value.f = (float)i;
            } else {
                value.i = i;
            }
        }
        memcpy(M_StackWord(vm, at), &value, sizeof(value));
    }
    if (old != 0) {
        int32_t base = 0;
        EnemyEcl_StackPopWord(vm, &base);
        stack->sp = old;
        memcpy(M_StackWord(vm, old - 4), &base, 4);
        int32_t time = 0;
        memcpy(&time, &source->time, sizeof(time));
        EnemyEcl_StackPushWord(vm, time);
        EnemyEcl_StackPushWord(vm, source->pc + 1);
    } else {
        stack->sp = 4;
        EnemyEcl_StackPushWord(vm, 0);
        EnemyEcl_StackPushWord(vm, 0);
    }
    ECL_VM *const previous = script->active;
    script->active = vm;
    EnemyEcl_Restart(script, instr->target);
    if (vm->pc < 0) {
        source->pc = -1;
        return;
    }
    script->active = previous;
}

RESULT EnemyEcl_CreateScript(
    ECL_SCRIPT *const script, const int32_t sub, const uint8_t rank,
    const ECL_HOST *const host)
{
    memset(script, 0, sizeof(*script));
    script->root.pc = -1;
    FAIL_IF(
        sub < 0 || sub >= EnemyEcl_GetSubCount(), "Invalid ECL subroutine %d",
        sub);
    FAIL_IF(
        host == nullptr || host->execute == nullptr || host->read_int == nullptr
            || host->int_pointer == nullptr || host->read_float == nullptr
            || host->float_pointer == nullptr,
        "Incomplete ECL host");
    script->host = host;
    script->root.id = -1;
    script->root.rank = rank;
    script->active = &script->root;
    EnemyEcl_Restart(script, sub);
    return OK;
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

void EnemyEcl_DestroyScript(ECL_SCRIPT *const script)
{
    EnemyEcl_FreeChildren(script);
    memset(script, 0, sizeof(*script));
    script->root.pc = -1;
}

void EnemyEcl_Restart(ECL_SCRIPT *const script, const int32_t sub)
{
    script->active->pc = sub < 0 || sub >= EnemyEcl_GetSubCount()
        ? -1
        : EnemyEcl_GetSub(sub)->first;
    script->active->time = 0.0f;
}

ECL_RUN EnemyEcl_RunScript(ECL_SCRIPT *const script, const float delta)
{
    const ECL_VM *const root = &script->root;
    for (ECL_VM *vm = &script->root; vm != nullptr;) {
        ECL_VM *const next = vm->next;
        script->active = vm;
        if (!M_RunVm(script, vm, delta)) {
            if (vm == root) {
                return ECL_RUN_DELETE;
            }
            ECL_VM *before = &script->root;
            while (before->next != vm) {
                before = before->next;
            }
            before->next = vm->next;
            Mem_Free(vm);
        }
        vm = next;
    }
    script->active = &script->root;
    return ECL_RUN_CONTINUE;
}
