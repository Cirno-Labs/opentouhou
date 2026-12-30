#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_ecl_builder.h"
#include "th11/data.h"
#include "th11/enemy/ecl/vm.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <string.h>

#define M_HOST_RECORD 900
#define M_HOST_WAIT 901
#define M_HOST_REDIRECT 902

static char *m_Directory;
static uint8_t m_Bytes[32768];
static ECL_SCRIPT m_Script;
static int32_t m_Ints[16];
static float m_Floats[16];
static int32_t m_Order[64];
static int32_t m_Count;
static bool m_Wait;
static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };

static const int16_t m_IntegerOps[] = {
    ECL_OP_ADD_INT,       ECL_OP_SUB_INT,           ECL_OP_MUL_INT,
    ECL_OP_DIV_INT,       ECL_OP_MOD_INT,           ECL_OP_EQUAL_INT,
    ECL_OP_NOT_EQUAL_INT, ECL_OP_LESS_INT,          ECL_OP_LESS_EQUAL_INT,
    ECL_OP_GREATER_INT,   ECL_OP_GREATER_EQUAL_INT, ECL_OP_OR,
    ECL_OP_AND,           ECL_OP_BIT_XOR,           ECL_OP_BIT_OR,
    ECL_OP_BIT_AND,
};

static const int32_t m_IntegerExpected[] = {
    10, 4, 21, 2, 1, 0, 1, 0, 0, 1, 1, 1, 1, 4, 7, 3,
};

static const int16_t m_FloatOps[] = {
    ECL_OP_ADD_FLOAT,           ECL_OP_SUB_FLOAT,        ECL_OP_MUL_FLOAT,
    ECL_OP_DIV_FLOAT,           ECL_OP_EQUAL_FLOAT,      ECL_OP_NOT_EQUAL_FLOAT,
    ECL_OP_LESS_FLOAT,          ECL_OP_LESS_EQUAL_FLOAT, ECL_OP_GREATER_FLOAT,
    ECL_OP_GREATER_EQUAL_FLOAT,
};

static const float m_FloatExpected[] = {
    10, 4, 21, 7.0f / 3.0f, 0, 1, 0, 0, 1, 1,
};

static const int32_t m_RetailRoutineCounts[] = { 0, 0, 1, 1, 0, 0, 0 };

static ECL_STEP M_Execute(
    void *const context, ECL_SCRIPT *const script, const ECL_INSTR *const instr)
{
    CHECK(context == m_Ints);
    if (instr->opcode == M_HOST_WAIT && m_Wait) {
        return ECL_STEP_WAIT;
    }
    if (instr->opcode == M_HOST_REDIRECT) {
        script->active->pc++;
    }
    if (instr->opcode == M_HOST_RECORD) {
        CHECK(m_Count < 64);
        m_Order[m_Count++] = script->active->id;
    }
    return ECL_STEP_NEXT;
}

static int32_t M_ReadInt(void *const context, const int32_t reference)
{
    CHECK(context == m_Ints);
    CHECK(reference <= -100 && reference > -116);
    return m_Ints[-reference - 100];
}

static int32_t *M_IntPointer(void *const context, const int32_t reference)
{
    CHECK(context == m_Ints);
    CHECK(reference <= -100 && reference > -116);
    return &m_Ints[-reference - 100];
}

static float M_ReadFloat(void *const context, const int32_t reference)
{
    CHECK(context == m_Ints);
    CHECK(reference <= -100 && reference > -116);
    return m_Floats[-reference - 100];
}

static float *M_FloatPointer(void *const context, const int32_t reference)
{
    CHECK(context == m_Ints);
    if (reference == -1) {
        return &m_Floats[15];
    }
    CHECK(reference <= -100 && reference > -116);
    return &m_Floats[-reference - 100];
}

static const ECL_HOST m_Host = {
    .context = m_Ints,
    .execute = M_Execute,
    .read_int = M_ReadInt,
    .int_pointer = M_IntPointer,
    .read_float = M_ReadFloat,
    .float_pointer = M_FloatPointer,
};

static TH11_ECL_INSTR M_MakeIntInstruction(
    const int16_t opcode, const int32_t value)
{
    return (TH11_ECL_INSTR) {
        .opcode = opcode,
        .word_count = 1,
        .arg_count = 1,
        .words = { { .i = value } },
    };
}

static TH11_ECL_INSTR M_MakeFloatInstruction(
    const int16_t opcode, const float value)
{
    return (TH11_ECL_INSTR) {
        .opcode = opcode,
        .word_count = 1,
        .arg_count = 1,
        .words = { { .f = value } },
    };
}

static TH11_ECL_INSTR M_MakeIntDestination(
    const int16_t opcode, const int32_t reference)
{
    TH11_ECL_INSTR result = M_MakeIntInstruction(opcode, reference);
    result.param_mask = 1;
    return result;
}

static TH11_ECL_INSTR M_MakeFloatDestination(
    const int16_t opcode, const float reference)
{
    TH11_ECL_INSTR result = M_MakeFloatInstruction(opcode, reference);
    result.param_mask = 1;
    return result;
}

static TH11_ECL_INSTR M_Call(const int16_t opcode, const char *const name)
{
    TH11_ECL_INSTR result = { .opcode = opcode, .arg_count = 1 };
    result.word_count = Th11Ecl_PutName(result.words, name);
    return result;
}

static TH11_ECL_INSTR M_Child(const char *const name, const int32_t id)
{
    TH11_ECL_INSTR result = M_Call(ECL_OP_SPAWN_CHILD_ID, name);
    result.words[result.word_count++].i = id;
    result.arg_count++;
    return result;
}

static void M_Load(const TH11_ECL_SUB *const subs, const int32_t count)
{
    memset(m_Ints, 0, sizeof(m_Ints));
    memset(m_Floats, 0, sizeof(m_Floats));
    memset(m_Order, 0, sizeof(m_Order));
    m_Count = 0;
    m_Wait = false;
    m_Directory = TestDir_Prepare("ecl_vm");
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
    const size_t size =
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, count);
    Th11Data_WriteFile(m_Directory, "stage01.ecl", m_Bytes, size);
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    CHECK(Result_Log(EnemyEcl_Load(1), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        EnemyEcl_CreateScript(&m_Script, EnemyEcl_FindSub("main"), 1, &m_Host),
        LOG_LEVEL_ERROR));
}

static void M_End(void)
{
    EnemyEcl_DestroyScript(&m_Script);
    EnemyEcl_Free();
    GfxRecorder_Stop();
    Th11Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_RunBody(const TH11_ECL_INSTR *const body, const int32_t count)
{
    const TH11_ECL_SUB subs[] = { { "main", body, count } };
    M_Load(subs, 1);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1.0f), ECL_RUN_DELETE);
}

TEST(integer_arithmetic_predicates_and_wrapping)
{
    for (int32_t n = 0; n < 16; n++) {
        const TH11_ECL_INSTR body[] = {
            M_MakeIntInstruction(ECL_OP_PUSH_INT, 7),
            M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 3.75f),
            M_MakeIntInstruction(m_IntegerOps[n], 0),
            M_MakeIntDestination(ECL_OP_POP_INT, -100),
            M_MakeIntInstruction(ECL_OP_DELETE, 0),
        };
        M_RunBody(body, 5);
        CHECK_EQ_INT(m_Ints[0], m_IntegerExpected[n]);
        M_End();
    }
    const TH11_ECL_INSTR body[] = {
        M_MakeIntInstruction(ECL_OP_PUSH_INT, INT32_MAX),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 1),
        M_MakeIntInstruction(ECL_OP_ADD_INT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -100),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, INT32_MIN),
        M_MakeIntInstruction(ECL_OP_NEGATE_INT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -101),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, INT32_MIN),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, -1),
        M_MakeIntInstruction(ECL_OP_MUL_INT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -102),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, INT32_MIN),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 1),
        M_MakeIntInstruction(ECL_OP_SUB_INT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -103),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    M_RunBody(body, 16);
    CHECK_EQ_INT(m_Ints[0], INT32_MIN);
    CHECK_EQ_INT(m_Ints[1], INT32_MIN);
    CHECK_EQ_INT(m_Ints[2], INT32_MIN);
    CHECK_EQ_INT(m_Ints[3], INT32_MAX);
    M_End();
}

TEST(float_arithmetic_comparisons_and_typed_conversion)
{
    for (int32_t n = 0; n < 10; n++) {
        const TH11_ECL_INSTR body[] = {
            M_MakeIntInstruction(ECL_OP_PUSH_INT, 7),
            M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 3),
            M_MakeIntInstruction(m_FloatOps[n], 0),
            M_MakeFloatDestination(ECL_OP_POP_FLOAT, -100),
            M_MakeIntInstruction(ECL_OP_DELETE, 0),
        };
        M_RunBody(body, 5);
        CHECK(m_Floats[0] == m_FloatExpected[n]);
        M_End();
    }
}

TEST(unary_math_and_float_raw_bit_negation)
{
    const TH11_ECL_INSTR body[] = {
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 0),
        M_MakeIntInstruction(ECL_OP_NOT_INT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -100),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 0),
        M_MakeIntInstruction(ECL_OP_NOT_FLOAT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -101),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 0.75f),
        M_MakeIntInstruction(ECL_OP_SIN, 0),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -100),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 0.75f),
        M_MakeIntInstruction(ECL_OP_COS, 0),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -101),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 2),
        M_MakeIntInstruction(ECL_OP_SQRT, 0),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -102),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 1),
        M_MakeIntInstruction(ECL_OP_NEGATE_FLOAT, 0),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -103),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    M_RunBody(body, 19);
    CHECK_EQ_INT(m_Ints[0], 1);
    CHECK_EQ_INT(m_Ints[1], 1);
    CHECK(m_Floats[0] == X87_Sin(0.75f));
    CHECK(m_Floats[1] == X87_Cos(0.75f));
    CHECK(m_Floats[2] == X87_Sqrt(2));
    uint32_t bits;
    memcpy(&bits, &m_Floats[3], 4);
    CHECK_EQ_INT(bits, 0xc0800000u);
    M_End();
}

TEST(frame_locals_decrement_and_balanced_free)
{
    const TH11_ECL_INSTR body[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 8),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 12),
        M_MakeIntDestination(ECL_OP_POP_INT, 0),
        M_MakeIntDestination(ECL_OP_DECREMENT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -100),
        M_MakeIntDestination(ECL_OP_PUSH_INT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -101),
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 4),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 3.5f),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, 0),
        M_MakeFloatDestination(ECL_OP_PUSH_FLOAT, 0),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -100),
        M_MakeIntInstruction(ECL_OP_STACK_FREE, 0),
        M_MakeIntDestination(ECL_OP_PUSH_INT, 0),
        M_MakeIntDestination(ECL_OP_POP_INT, -102),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    M_RunBody(body, 16);
    CHECK_EQ_INT(m_Ints[0], 12);
    CHECK_EQ_INT(m_Ints[1], 11);
    CHECK_EQ_INT(m_Ints[2], 11);
    CHECK(m_Floats[0] == 3.5f);
    M_End();
}

TEST(rank_fractional_time_double_delay_and_host_wait)
{
    TH11_ECL_INSTR skipped = M_MakeIntInstruction(ECL_OP_DELETE, 0);
    skipped.rank_mask = 2;
    TH11_ECL_INSTR future = M_MakeIntInstruction(M_HOST_RECORD, 0);
    future.time = 1;
    const TH11_ECL_INSTR body[] = {
        skipped,
        M_MakeIntInstruction(M_HOST_WAIT, 0),
        future,
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    const TH11_ECL_SUB subs[] = { { "main", body, 4 } };
    M_Load(subs, 1);
    m_Wait = true;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 0.5f), ECL_RUN_CONTINUE);
    CHECK(m_Script.root.time == 0);
    CHECK_EQ_INT(m_Script.root.pc, EnemyEcl_GetSub(0)->first + 1);
    m_Wait = false;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 0.5f), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 0.5f), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 0.5f), ECL_RUN_DELETE);
    CHECK_EQ_INT(m_Count, 1);
    M_End();
    TH11_ECL_INSTR delay[] = {
        M_MakeIntInstruction(ECL_OP_WAIT, 16777217),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    const TH11_ECL_SUB delayed[] = { { "main", delay, 2 } };
    M_Load(delayed, 1);
    m_Script.root.time = 16777216.0f;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 0.25f), ECL_RUN_CONTINUE);
    CHECK(m_Script.root.time == -0.75f);
    M_End();
}

TEST(host_next_uses_changed_pc_and_base_host_is_real_noop)
{
    const TH11_ECL_INSTR body[] = {
        M_MakeIntInstruction(ECL_OP_NOP, 0),
        M_MakeIntInstruction(M_HOST_REDIRECT, 0),
        M_MakeIntInstruction(M_HOST_RECORD, 0),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    M_RunBody(body, 4);
    CHECK_EQ_INT(m_Count, 0);
    EnemyEcl_DestroyScript(&m_Script);
    CHECK(Result_Log(
        EnemyEcl_CreateScript(&m_Script, 0, 1, &g_EclBaseHost),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    CHECK_EQ_INT(g_EclBaseHost.read_int(nullptr, -900), 0);
    CHECK(g_EclBaseHost.read_float(nullptr, -900) == 0);
    CHECK(g_EclBaseHost.int_pointer(nullptr, -900) == nullptr);
    CHECK(g_EclBaseHost.float_pointer(nullptr, -900) == nullptr);
    M_End();
}

TEST(conditional_and_unconditional_jumps_reset_clock)
{
    TH11_ECL_INSTR zero = {
        .opcode = ECL_OP_JUMP_ZERO,
        .word_count = 2,
        .words = { { 2 }, { 3 } },
    };
    TH11_ECL_INSTR nonzero = {
        .opcode = ECL_OP_JUMP_NOT_ZERO,
        .word_count = 2,
        .words = { { 2 }, { 4 } },
    };
    TH11_ECL_INSTR jump = {
        .opcode = ECL_OP_JUMP,
        .word_count = 2,
        .words = { { 2 }, { -1 } },
    };
    const TH11_ECL_INSTR body[] = {
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 0),
        zero,
        M_MakeIntInstruction(M_HOST_RECORD, 0),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 1),
        nonzero,
        M_MakeIntInstruction(M_HOST_RECORD, 0),
        jump,
        M_MakeIntInstruction(M_HOST_RECORD, 0),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    const TH11_ECL_SUB subs[] = { { "main", body, 9 } };
    M_Load(subs, 1);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 0.5f), ECL_RUN_CONTINUE);
    CHECK(m_Script.root.time == -0.5f);
    CHECK_EQ_INT(m_Count, 0);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 0.5f), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 0.5f), ECL_RUN_DELETE);
    M_End();
}

TEST(nested_calls_transfer_types_and_preserve_fractional_return_time)
{
    TH11_ECL_INSTR call = M_Call(ECL_OP_CALL, "callee");
    call.param_mask = 6;
    call.arg_count = 3;
    call.words[call.word_count++].i = 'i' | ('f' << 8);
    call.words[call.word_count++].i = -1;
    call.words[call.word_count++].i = 'g' | ('i' << 8);
    call.words[call.word_count++].f = -1;
    const TH11_ECL_INSTR body[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 0),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 8.75f),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 6),
        call,
        M_MakeIntInstruction(M_HOST_WAIT, 0),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    const TH11_ECL_INSTR callee[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 8),
        M_MakeFloatDestination(ECL_OP_PUSH_FLOAT, 0),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -100),
        M_MakeIntDestination(ECL_OP_PUSH_INT, 4),
        M_MakeIntDestination(ECL_OP_POP_INT, -100),
        M_Call(ECL_OP_CALL, "leaf"),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    const TH11_ECL_INSTR leaf[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 0),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    const TH11_ECL_SUB subs[] = {
        { "callee", callee, 7 },
        { "leaf", leaf, 2 },
        { "main", body, 6 },
    };
    M_Load(subs, 3);
    m_Wait = true;
    m_Script.root.time = 0.75f;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK(m_Script.root.time == 0.75f);
    CHECK(m_Floats[0] == 6);
    CHECK_EQ_INT(m_Ints[0], 8);
    m_Wait = false;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    M_End();
}

TEST(calls_can_return_to_instruction_index_zero_and_missing_targets_end_caller)
{
    const TH11_ECL_INSTR body[] = {
        M_Call(ECL_OP_CALL, "leaf"),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    const TH11_ECL_INSTR leaf[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 0),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    const TH11_ECL_SUB subs[] = { { "main", body, 2 }, { "leaf", leaf, 2 } };
    M_Load(subs, 2);
    // Actor callers may establish a nonempty frame before calling instruction
    // zero.
    EnemyEcl_StackPushWord(&m_Script.root, 0);
    CHECK_EQ_INT(m_Script.root.pc, 0);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    M_End();
    const TH11_ECL_INSTR missing[] = {
        M_Call(ECL_OP_CALL, "absent"),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    M_RunBody(missing, 2);
    CHECK_EQ_INT(m_Script.root.pc, -1);
    M_End();
}

TEST(children_run_in_snapshot_order_and_flags_do_not_pause)
{
    TH11_ECL_INSTR future = M_MakeIntInstruction(ECL_OP_DELETE, 0);
    future.time = 10;
    TH11_ECL_INSTR state = M_MakeIntInstruction(ECL_OP_SET_CHILD_STATE, 7);
    state.word_count = 2;
    state.words[1].i = 123;
    const TH11_ECL_INSTR main[] = {
        M_Child("child", 7),
        M_Child("child", 7),
        M_MakeIntInstruction(ECL_OP_PAUSE_CHILD, 7),
        state,
        M_MakeIntInstruction(M_HOST_RECORD, 0),
        future,
    };
    const TH11_ECL_INSTR child[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 0),
        M_MakeIntInstruction(M_HOST_RECORD, 0),
        M_Child("baby", 8),
        future,
    };
    const TH11_ECL_INSTR baby[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 0),
        M_MakeIntInstruction(M_HOST_RECORD, 0),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    const TH11_ECL_SUB subs[] = {
        { "baby", baby, 3 },
        { "child", child, 4 },
        { "main", main, 6 },
    };
    M_Load(subs, 3);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Count, 1);
    CHECK(m_Script.root.next->flag);
    CHECK_EQ_INT(m_Script.root.next->state, 123);
    CHECK_EQ_INT(m_Script.root.next->next->state, 0);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Count, 5);
    CHECK_EQ_INT(m_Order[0], -1);
    CHECK_EQ_INT(m_Order[1], 7);
    CHECK_EQ_INT(m_Order[2], 7);
    CHECK_EQ_INT(m_Order[3], 8);
    CHECK_EQ_INT(m_Order[4], 8);
    CHECK(m_Script.active == &m_Script.root);
    EnemyEcl_FreeChildren(&m_Script);
    CHECK(m_Script.root.next == nullptr);
    M_End();
}

TEST(thread_resume_kill_all_and_root_early_end)
{
    TH11_ECL_INSTR future = M_MakeIntInstruction(ECL_OP_DELETE, 0);
    future.time = 10;
    const TH11_ECL_INSTR main[] = {
        M_Child("child", 1),
        M_MakeIntInstruction(ECL_OP_PAUSE_CHILD, 1),
        M_MakeIntInstruction(ECL_OP_RESUME_CHILD, 1),
        M_MakeIntInstruction(M_HOST_WAIT, 0),
        M_MakeIntInstruction(ECL_OP_KILL_CHILD, 1),
        M_Child("child", 2),
        M_MakeIntInstruction(ECL_OP_KILL_CHILDREN, 0),
        future,
    };
    const TH11_ECL_INSTR child[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 0),
        M_MakeIntInstruction(M_HOST_RECORD, 0),
        future,
    };
    const TH11_ECL_SUB subs[] = { { "child", child, 3 }, { "main", main, 8 } };
    M_Load(subs, 2);
    m_Wait = true;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK(!m_Script.root.next->flag);
    m_Wait = false;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Count, 0);
    // Newly born children are outside this scheduler snapshot, even when ended.
    CHECK(m_Script.root.next != nullptr);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK(m_Script.root.next == nullptr);
    M_End();
    const TH11_ECL_INSTR ends[] = {
        M_Call(ECL_OP_SPAWN_CHILD, "child"),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    const TH11_ECL_SUB ending[] = {
        { "child", child, 3 },
        { "main", ends, 2 },
    };
    M_Load(ending, 2);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    CHECK_EQ_INT(m_Count, 0);
    CHECK(m_Script.root.next != nullptr);
    M_End();
}

TEST(child_can_end_main_and_completed_pass_restores_active_root)
{
    TH11_ECL_INSTR future = M_MakeIntInstruction(ECL_OP_DELETE, 0);
    future.time = 10;
    const TH11_ECL_INSTR main[] = { M_Child("child", 3), future };
    const TH11_ECL_INSTR child[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 0),
        M_MakeIntInstruction(ECL_OP_KILL_CHILD, -1),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    const TH11_ECL_SUB subs[] = { { "child", child, 3 }, { "main", main, 2 } };
    M_Load(subs, 2);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    CHECK_EQ_INT(m_Script.root.pc, -1);
    CHECK(m_Script.root.next == nullptr);
    CHECK(m_Script.active == &m_Script.root);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    M_End();
}

TEST(unaligned_frame_locals_and_call_metadata_preserve_byte_offsets)
{
    TH11_ECL_INSTR call = M_Call(ECL_OP_CALL, "callee");
    call.arg_count = 2;
    call.words[call.word_count++].i = 'i' | ('f' << 8);
    call.words[call.word_count++].i = 19;
    const TH11_ECL_INSTR body[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 9),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 41),
        M_MakeIntDestination(ECL_OP_POP_INT, 1),
        M_MakeIntDestination(ECL_OP_DECREMENT, 1),
        M_MakeIntDestination(ECL_OP_POP_INT, -100),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 3.5f),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, 5),
        call,
        M_MakeIntDestination(ECL_OP_PUSH_INT, 1),
        M_MakeIntDestination(ECL_OP_POP_INT, -101),
        M_MakeFloatDestination(ECL_OP_PUSH_FLOAT, 5),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -100),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    const TH11_ECL_INSTR callee[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 5),
        M_MakeFloatDestination(ECL_OP_PUSH_FLOAT, 0),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -101),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 2.75f),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, 1),
        M_MakeFloatDestination(ECL_OP_PUSH_FLOAT, 1),
        M_MakeIntDestination(ECL_OP_POP_INT, -102),
        M_MakeIntInstruction(ECL_OP_RETURN, 0),
    };
    const TH11_ECL_SUB subs[] = {
        { "callee", callee, 8 },
        { "main", body, 13 },
    };
    M_Load(subs, 2);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    CHECK_EQ_INT(m_Ints[0], 41);
    CHECK_EQ_INT(m_Ints[1], 40);
    CHECK_EQ_INT(m_Ints[2], 2);
    CHECK(m_Floats[0] == 3.5f);
    CHECK(m_Floats[1] == 19);
    M_End();
}

TEST(pop_destinations_can_overlap_the_source_word_and_overwrite_the_tag)
{
    const TH11_ECL_INSTR body[] = {
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 1.75f),
        M_MakeIntDestination(ECL_OP_POP_INT, 2),
        M_MakeIntDestination(ECL_OP_PUSH_INT, 2),
        M_MakeIntDestination(ECL_OP_POP_INT, -100),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 0x3f800066),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, 0),
        M_MakeFloatDestination(ECL_OP_PUSH_FLOAT, 0),
        M_MakeFloatDestination(ECL_OP_POP_FLOAT, -100),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    M_RunBody(body, 9);
    CHECK_EQ_INT(m_Ints[0], 1);
    uint32_t bits;
    memcpy(&bits, &m_Floats[0], 4);
    CHECK_EQ_INT(bits, 0x3f800066);
    M_End();
}

TEST(trace_consumes_typed_stack_references_in_format_order)
{
    TH11_ECL_INSTR trace = M_Call(ECL_OP_DEBUG_PRINT, "%% %d %q %f");
    trace.arg_count = 3;
    trace.param_mask = 6;
    trace.words[trace.word_count++].i = 'f' | ('i' << 8);
    trace.words[trace.word_count++].f = -1;
    trace.words[trace.word_count++].i = 'i' | ('f' << 8);
    trace.words[trace.word_count++].i = -1;
    const TH11_ECL_INSTR body[] = {
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 91),
        M_MakeIntInstruction(ECL_OP_PUSH_INT, 2),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 3.5f),
        trace,
        M_MakeIntDestination(ECL_OP_POP_INT, -100),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    M_RunBody(body, 6);
    CHECK_EQ_INT(m_Ints[0], 91);
    CHECK_EQ_INT(m_Script.root.stack.sp, 0);
    M_End();
}

TEST(geometry_observes_native_operand_order_and_global_destinations)
{
    TH11_ECL_INSTR polar = {
        .opcode = ECL_OP_POLAR,
        .word_count = 4,
        .arg_count = 4,
        .param_mask = 15,
        .words = { { .f = -100 }, { .f = -101 }, { .f = -1 }, { .f = -1 } },
    };
    TH11_ECL_INSTR length = {
        .opcode = ECL_OP_LENGTH_SQUARED,
        .word_count = 3,
        .arg_count = 3,
        .param_mask = 1,
        .words = {
            { .f = -102 },
            { .f = 3 },
            { .f = 4 },
        },
    };
    TH11_ECL_INSTR angle = {
        .opcode = ECL_OP_ANGLE,
        .word_count = 4,
        .arg_count = 4,
        .param_mask = 15,
        .words = { { .f = -100 }, { .f = -101 }, { .f = -102 }, { .f = -103 } },
    };
    const TH11_ECL_INSTR body[] = {
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 0),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 5),
        polar,
        length,
        angle,
        M_MakeFloatDestination(ECL_OP_NORMALIZE_ANGLE, -104),
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    const TH11_ECL_SUB subs[] = { { "main", body, 7 } };
    M_Load(subs, 1);
    m_Floats[3] = 4;
    m_Floats[4] = MATH_TWO_PI + 0.5f;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    CHECK(m_Floats[0] == X87_Atan2(4, 20));
    CHECK(m_Floats[1] == 0);
    CHECK(m_Floats[2] == 25);
    CHECK(m_Floats[4] == 0.5f);
    M_End();
}

TEST(normalize_and_positive_radius_polar_preserve_signed_zero)
{
    const TH11_ECL_INSTR negative_polar = {
        .opcode = ECL_OP_POLAR,
        .word_count = 4,
        .arg_count = 4,
        .param_mask = 3,
        .words = {
            { .f = -102 },
            { .f = -103 },
            { .f = -0.0f },
            { .f = 5.0f },
        },
    };
    const TH11_ECL_INSTR positive_polar = {
        .opcode = ECL_OP_POLAR,
        .word_count = 4,
        .arg_count = 4,
        .param_mask = 3,
        .words = {
            { .f = -104 },
            { .f = -105 },
            { .f = 0.0f },
            { .f = 5.0f },
        },
    };
    const TH11_ECL_INSTR body[] = {
        M_MakeFloatDestination(ECL_OP_NORMALIZE_ANGLE, -100),
        M_MakeFloatDestination(ECL_OP_NORMALIZE_ANGLE, -101),
        negative_polar,
        positive_polar,
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    const TH11_ECL_SUB subs[] = { { "main", body, 5 } };
    M_Load(subs, 1);
    m_Floats[0] = -0.0f;
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    uint32_t bits[6];
    memcpy(bits, m_Floats, sizeof(bits));
    CHECK_EQ_INT(bits[0], 0x80000000);
    CHECK_EQ_INT(bits[1], 0);
    CHECK_EQ_INT(bits[2], 0x40a00000);
    CHECK_EQ_INT(bits[3], 0x80000000);
    CHECK_EQ_INT(bits[4], 0x40a00000);
    CHECK_EQ_INT(bits[5], 0);
    M_End();
}

TEST(angle_stack_references_read_end_x_end_y_start_x_start_y)
{
    const TH11_ECL_INSTR angle = {
        .opcode = ECL_OP_ANGLE,
        .word_count = 4,
        .arg_count = 4,
        .param_mask = 15,
        .words = { { .f = -1 }, { .f = -1 }, { .f = -1 }, { .f = -1 } },
    };
    const TH11_ECL_INSTR body[] = {
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 2),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 4),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 8),
        M_MakeFloatInstruction(ECL_OP_PUSH_FLOAT, 9),
        angle,
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    M_RunBody(body, 6);
    CHECK(m_Floats[15] == X87_Atan2(6, 5));
    CHECK_EQ_INT(m_Script.root.stack.sp, 0);
    M_End();
}

TEST(public_helpers_preserve_empty_pop_contract_and_hardware_reference_mask)
{
    const TH11_ECL_INSTR body[] = { M_MakeIntInstruction(ECL_OP_DELETE, 0) };
    const TH11_ECL_SUB subs[] = { { "main", body, 1 } };
    M_Load(subs, 1);
    const ECL_INSTR *const instr = EnemyEcl_GetInstr(0);
    int32_t integer = 77;
    float real = 12.5f;
    CHECK(!EnemyEcl_StackPopWord(&m_Script.root, &integer));
    EnemyEcl_StackPopInt(&m_Script.root, &integer);
    EnemyEcl_StackPopFloat(&m_Script.root, &real);
    CHECK_EQ_INT(integer, 77);
    CHECK(real == 12.5f);
    CHECK_EQ_INT(EnemyEcl_GetIntOperand(&m_Script, instr, -1, 0), -1);
    CHECK(EnemyEcl_GetFloatOperand(&m_Script, instr, -1, 0) == -1);
    M_End();
    TH11_ECL_INSTR referenced = M_MakeIntDestination(ECL_OP_PUSH_INT, -1);
    const TH11_ECL_INSTR refs[] = {
        referenced,
        M_MakeIntInstruction(ECL_OP_DELETE, 0),
    };
    const TH11_ECL_SUB rsubs[] = { { "main", refs, 2 } };
    M_Load(rsubs, 1);
    const ECL_INSTR *const ref = EnemyEcl_GetInstr(0);
    CHECK_EQ_INT(EnemyEcl_GetIntArg(&m_Script, ref, 0), 0);
    CHECK_EQ_INT(EnemyEcl_GetIntOperand(&m_Script, ref, -1, 32), -1);
    CHECK(EnemyEcl_GetFloatOperand(&m_Script, ref, -1, 32) == -1);
    EnemyEcl_StackPushFloat(&m_Script.root, 8.75f);
    CHECK_EQ_INT(EnemyEcl_GetIntOperand(&m_Script, ref, -1, 32), 8);
    EnemyEcl_StackPushInt(&m_Script.root, 13);
    CHECK(EnemyEcl_GetFloatOperand(&m_Script, ref, -1, 32) == 13);
    M_End();
}

TEST(stack_capacity_strict_checks_and_raw_tags)
{
    const TH11_ECL_INSTR body[] = { M_MakeIntInstruction(ECL_OP_DELETE, 0) };
    const TH11_ECL_SUB subs[] = { { "main", body, 1 } };
    M_Load(subs, 1);
    ECL_VM *const vm = &m_Script.root;
    vm->stack.sp = 4088;
    EnemyEcl_StackPushInt(vm, 123);
    CHECK_EQ_INT(vm->stack.sp, 4096);
    EnemyEcl_StackPushFloat(vm, 7);
    CHECK_EQ_INT(vm->stack.sp, 4096);
    int32_t word = 0;
    EnemyEcl_StackPopInt(vm, &word);
    CHECK_EQ_INT(word, 123);
    vm->stack.sp = 4092;
    EnemyEcl_StackPushWord(vm, 9);
    CHECK_EQ_INT(vm->stack.sp, 4092);
    vm->stack.sp = 4088;
    EnemyEcl_StackPushWord(vm, 9);
    CHECK_EQ_INT(vm->stack.sp, 4092);
    CHECK(EnemyEcl_StackPopWord(vm, &word));
    CHECK_EQ_INT(word, 9);
    vm->stack.sp = 0;
    EnemyEcl_StackPushWord(vm, 'z');
    EnemyEcl_StackPushWord(vm, 0x3f800000);
    float real = 0;
    EnemyEcl_StackPopFloat(vm, &real);
    CHECK(real == 1);
    M_End();
}

TEST(restart_preserves_stack_children_and_invalid_creation_is_empty)
{
    TH11_ECL_INSTR future = M_MakeIntInstruction(ECL_OP_DELETE, 0);
    future.time = 9;
    const TH11_ECL_INSTR main[] = {
        M_Call(ECL_OP_SPAWN_CHILD, "child"),
        future,
    };
    const TH11_ECL_INSTR child[] = {
        M_MakeIntInstruction(ECL_OP_STACK_ALLOC, 0),
        future,
    };
    const TH11_ECL_SUB subs[] = { { "child", child, 2 }, { "main", main, 2 } };
    M_Load(subs, 2);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_CONTINUE);
    EnemyEcl_StackPushInt(&m_Script.root, 17);
    ECL_VM *const children = m_Script.root.next;
    EnemyEcl_Restart(&m_Script, EnemyEcl_FindSub("child"));
    CHECK(m_Script.root.next == children);
    CHECK_EQ_INT(m_Script.root.stack.sp, 8);
    CHECK(m_Script.root.time == 0);
    EnemyEcl_Restart(&m_Script, -1);
    CHECK_EQ_INT(EnemyEcl_RunScript(&m_Script, 1), ECL_RUN_DELETE);
    EnemyEcl_DestroyScript(&m_Script);
    RESULT result = EnemyEcl_CreateScript(&m_Script, -1, 1, &m_Host);
    CHECK(!Result_Ignore(result));
    CHECK(
        m_Script.host == nullptr && m_Script.active == nullptr
        && m_Script.root.next == nullptr);
    EnemyEcl_DestroyScript(&m_Script);
    result = EnemyEcl_CreateScript(&m_Script, 0, 1, nullptr);
    CHECK(!Result_Ignore(result));
    M_End();
}

static void M_Retail(const int32_t batch)
{
    READER reader;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&reader), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    int32_t inventory = 0;
    int32_t loaded = 0;
    int32_t routines = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const char *const name =
            ArchiveEntry_GetName(Archive_GetEntry(archive, i));
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".ecl") != 0) {
            continue;
        }
        if (inventory++ % 7 != batch) {
            continue;
        }
        CHECK(Result_Log(EnemyEcl_LoadFile(name), LOG_LEVEL_ERROR));
        loaded++;
        for (int32_t sub = 0; sub < EnemyEcl_GetSubCount(); sub++) {
            const ECL_SUB *const routine = EnemyEcl_GetSub(sub);
            bool safe = routine->count >= 2 && routine->count <= 128;
            for (int32_t at = 0; safe && at < routine->count; at++) {
                const ECL_INSTR *const instr =
                    EnemyEcl_GetInstr(routine->first + at);
                safe = instr->opcode == ECL_OP_NOP
                    || instr->opcode == ECL_OP_STACK_ALLOC
                    || instr->opcode == ECL_OP_RETURN;
                if (instr->opcode == ECL_OP_STACK_ALLOC) {
                    safe = instr->word_count == 1 && instr->param_mask == 0
                        && instr->args[0].i >= 0 && instr->args[0].i < 4000;
                }
            }
            if (!safe) {
                continue;
            }
            const ECL_INSTR *const last =
                EnemyEcl_GetInstr(routine->first + routine->count - 1);
            safe =
                safe && last->opcode == ECL_OP_RETURN && last->rank_mask == 255;
            if (!safe) {
                continue;
            }
            CHECK_EQ_STR(routine->name, "BossCard2_at");
            CHECK(
                strcmp(name, "stage4c01c.ecl") == 0
                || strcmp(name, "stage04.ecl") == 0);
            ECL_SCRIPT script;
            CHECK(Result_Log(
                EnemyEcl_CreateScript(&script, sub, 255, &g_EclBaseHost),
                LOG_LEVEL_ERROR));
            // Straight-line routines cannot loop; all instructions become due
            // in one pass.
            script.root.time = 2147483648.0f;
            CHECK_EQ_INT(EnemyEcl_RunScript(&script, 1), ECL_RUN_DELETE);
            EnemyEcl_DestroyScript(&script);
            routines++;
            printf("    core routine %s:%s\n", name, routine->name);
        }
        EnemyEcl_Free();
    }
    CHECK_EQ_INT(inventory, 20);
    CHECK(loaded > 0);
    CHECK_EQ_INT(routines, m_RetailRoutineCounts[batch]);
    printf(
        "    ECL core batch %d: %d/20 files, %d terminating routines\n", batch,
        loaded, routines);
    GfxRecorder_Stop();
    Th11Data_Unmount();
    Archive_Close(archive);
}

TEST(retail_core_batch_1)
{
    M_Retail(0);
}

TEST(retail_core_batch_2)
{
    M_Retail(1);
}

TEST(retail_core_batch_3)
{
    M_Retail(2);
}

TEST(retail_core_batch_4)
{
    M_Retail(3);
}

TEST(retail_core_batch_5)
{
    M_Retail(4);
}

TEST(retail_core_batch_6)
{
    M_Retail(5);
}

TEST(retail_core_batch_7)
{
    M_Retail(6);
}
