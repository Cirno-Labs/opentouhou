#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/data.h"
#include "th10/enemy/ecl/file.h"

#include "core/base/memory.h"
#include "core/host/null.h"

#include <stdio.h>
#include <stdlib.h>

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static uint8_t m_Bytes[4096] = {};
static char *m_Directory = nullptr;

static void M_Write(const char *const name, const size_t size)
{
    Th10Data_WriteFile(m_Directory, name, m_Bytes, size);
}

static void M_Mount(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
}

static RESULT M_Load(void)
{
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    return EnemyEcl_Load(1);
}

static void M_Teardown(void)
{
    EnemyEcl_Free();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

static TH10_ECL_INSTR M_Call(const int16_t opcode, const char *const name)
{
    TH10_ECL_INSTR instr = { .opcode = opcode, .arg_count = 1 };
    instr.word_count = Th10Ecl_PutName(instr.words, name);
    return instr;
}

TEST(loads_subs_of_included_files_sorted_by_name)
{
    M_Mount("sorted");
    const TH10_ECL_INSTR called[] = {
        { .opcode = ECL_OP_STACK_ALLOC, .word_count = 1 },
        { .opcode = ECL_OP_RETURN },
    };
    const TH10_ECL_SUB included[] = {
        { "zeta", called, 2 },
        { "beta", called, 2 },
    };
    M_Write(
        "inc.ecl",
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, included, 2));
    const TH10_ECL_INSTR main[] = {
        M_Call(ECL_OP_CALL, "zeta"),
        { .opcode = ECL_OP_JUMP, .word_count = 2, .words = { { -1 } } },
    };
    const char *const includes[] = { "inc.ecl" };
    const TH10_ECL_SUB subs[] = { { "main", main, 2 } };
    M_Write(
        "stage01.ecl",
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), includes, 1, subs, 1));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 3);
    // The first file keeps its order; the included ones go in by name.
    CHECK_EQ_STR(EnemyEcl_GetSub(0)->name, "beta");
    CHECK_EQ_STR(EnemyEcl_GetSub(1)->name, "main");
    CHECK_EQ_STR(EnemyEcl_GetSub(2)->name, "zeta");
    const int32_t sub = EnemyEcl_FindSub("main");
    CHECK_EQ_INT(sub, 1);
    CHECK_EQ_INT(EnemyEcl_FindSub("gamma"), -1);
    const ECL_SUB *const found = EnemyEcl_GetSub(sub);
    CHECK_EQ_INT(found->count, 2);
    const ECL_INSTR *const call = EnemyEcl_GetInstr(found->first);
    CHECK_EQ_INT(call->opcode, ECL_OP_CALL);
    CHECK_EQ_INT(call->target, EnemyEcl_FindSub("zeta"));
    CHECK_EQ_INT(EnemyEcl_GetInstr(found->first + 1)->target, found->first);
    CHECK_EQ_INT(EnemyEcl_GetInstr(found->first)->rank_mask, 0xFF);
    CHECK_EQ_INT(EnemyEcl_GetAnmSlot(0), ECL_ANM_SLOT_BULLET);
    CHECK_EQ_INT(EnemyEcl_GetAnmSlot(1), -1);
    M_Teardown();
}

TEST(frees_every_listed_anm_when_an_include_lists_fewer)
{
    M_Mount("anm_count");
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 32.0f, 32.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "first.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "second.anm");
    const TH10_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
    const TH10_ECL_SUB included[] = { { "inc", body, 1 } };
    const char *const included_anms[] = { "first.anm" };
    M_Write(
        "inc.ecl",
        Th10Ecl_BuildListing(
            m_Bytes, sizeof(m_Bytes), included_anms, 1, nullptr, 0, included,
            1));
    const char *const anms[] = { "first.anm", "second.anm" };
    const char *const includes[] = { "inc.ecl" };
    const TH10_ECL_SUB subs[] = { { "main", body, 1 } };
    M_Write(
        "stage01.ecl",
        Th10Ecl_BuildListing(
            m_Bytes, sizeof(m_Bytes), anms, 2, includes, 1, subs, 1));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    const int32_t second = EnemyEcl_GetAnmSlot(2);
    CHECK_EQ_INT(second, ECL_ANM_SLOT_FIRST_LISTED + 1);
    CHECK(Anm_GetFile(second) != nullptr);
    EnemyEcl_Free();
    // The next stage loads its own file into the slot.
    CHECK(Anm_GetFile(second) == nullptr);
    M_Teardown();
}

static void M_CheckFails(
    const char *const case_name, const TH10_ECL_INSTR *const instrs,
    const int32_t count)
{
    M_Mount(case_name);
    const TH10_ECL_SUB subs[] = { { "main", instrs, count } };
    M_Write(
        "stage01.ecl",
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    const RESULT result = M_Load();
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    M_Teardown();
}

TEST(fails_on_an_unknown_opcode)
{
    const TH10_ECL_INSTR instrs[] = { { .opcode = 2 } };
    M_CheckFails("unknown", instrs, 1);
}

TEST(fails_on_a_call_to_no_sub)
{
    const TH10_ECL_INSTR instrs[] = { M_Call(ECL_OP_CALL, "nowhere") };
    M_CheckFails("no_sub", instrs, 1);
}

TEST(fails_on_a_jump_out_of_its_sub)
{
    const TH10_ECL_INSTR instrs[] = {
        { .opcode = ECL_OP_JUMP, .word_count = 2, .words = { { 1 } } },
    };
    M_CheckFails("jump", instrs, 1);
}

TEST(every_retail_file_loads)
{
    const char *const dir = getenv("TH10_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH10_DATA names no folder of th10 1.00a");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    for (int32_t stage = 1; stage <= 7; stage++) {
        CHECK(Result_Log(EnemyEcl_Load(stage), LOG_LEVEL_ERROR));
        int32_t instrs = 0;
        int32_t named = 0;
        for (int32_t sub = 0; sub < EnemyEcl_GetSubCount(); sub++) {
            const ECL_SUB *const found = EnemyEcl_GetSub(sub);
            for (int32_t i = 0; i < found->count; i++) {
                const ECL_INSTR *const instr =
                    EnemyEcl_GetInstr(found->first + i);
                CHECK(EnemyEcl_IsOp(instr->opcode));
                named += instr->target >= 0;
                instrs++;
            }
        }
        printf(
            "stage%02d: %d subs, %d instructions, %d jumps and names\n", stage,
            EnemyEcl_GetSubCount(), instrs, named);
        EnemyEcl_Free();
    }
    Anm_Shutdown();
    NullHost_CloseFiles();
}
