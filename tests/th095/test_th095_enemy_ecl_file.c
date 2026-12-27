#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "th095/enemy/ecl/file.h"
#include "th095/enemy/ecl/vars.h"

#include "core/base/memory.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory = nullptr;

// Writes b as test.ecl and loads it.
static RESULT M_Load(const char *const name, const ECL_BUILDER *const b)
{
    m_Directory = TestDir_Prepare(name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    EclBuilder_WriteFile(b, m_Directory, "test.ecl");
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    return EnemyEcl_Load("test.ecl");
}

static void M_Teardown(void)
{
    EnemyEcl_Free();
    Th095Data_Unmount();
    Mem_Free(m_Directory);
}

TEST(loads_the_instructions_of_each_subroutine)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t first = EclBuilder_BeginSub(&b);
    const int32_t second = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, first, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 7);
    ECL_BUILDER_INSTR(&b, first, 5, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, second, 2, ECL_OP_DELETE, 0, 0);
    CHECK(Result_Log(M_Load("instrs", &b), LOG_LEVEL_ERROR));
    CHECK(EnemyEcl_IsSub(first));
    CHECK(EnemyEcl_IsSub(second));
    CHECK(!EnemyEcl_IsSub(2));
    const ECL_INSTR *const set = EnemyEcl_GetInstr((int16_t)first, 0);
    CHECK_EQ_INT(set->time, 0);
    CHECK_EQ_INT(set->opcode, ECL_OP_SET_INT);
    CHECK_EQ_INT(set->param_mask, 1);
    CHECK_EQ_INT(set->args[0].i, ECL_VAR_INT_0);
    CHECK_EQ_INT(set->args[1].i, 7);
    CHECK_EQ_INT(EnemyEcl_GetInstr((int16_t)first, 1)->time, 5);
    CHECK_EQ_INT(EnemyEcl_GetInstr((int16_t)first, 2)->time, -1);
    CHECK_EQ_INT(EnemyEcl_GetInstr((int16_t)second, 0)->time, 2);
    M_Teardown();
}

TEST(resolves_the_byte_offset_of_a_jump_to_its_instruction)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const int32_t top = ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_NOP, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_NOP, 0, 0);
    const int32_t jump = (int32_t)b.sub_lengths[sub];
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_JUMP, 0, 0, (uint32_t)(top - jump));
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_DELETE, 0, 0);
    CHECK(Result_Log(M_Load("jump", &b), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_GetInstr((int16_t)sub, 2)->target, 0);
    M_Teardown();
}

TEST(a_jump_into_the_middle_of_an_instruction_fails_the_load)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_JUMP, 0, 0, 4);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    const RESULT result = M_Load("bad_jump", &b);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    M_Teardown();
}

TEST(loads_the_timeline_up_to_its_end)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 30, sub, 12.0f, 34.0f);
    CHECK(Result_Log(M_Load("timeline", &b), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_GetTimelineCount(), 1);
    const ECL_TIMELINE *const timeline = EnemyEcl_GetTimeline(0);
    const ECL_TIMELINE_INSTR *const spawn = &timeline->instrs[0];
    CHECK_EQ_INT(spawn->time, 30);
    CHECK_EQ_INT(spawn->opcode, ECL_TIMELINE_SPAWN);
    CHECK_EQ_INT(spawn->args[0].i, sub);
    CHECK(spawn->args[1].f == 12.0f);
    CHECK(spawn->args[2].f == 34.0f);
    CHECK(timeline->instrs[1].time < 0);
    M_Teardown();
}
