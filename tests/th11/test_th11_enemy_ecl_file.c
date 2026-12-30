#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_anm_builder.h"
#include "tests/th11/th11_data.h"
#include "tests/th11/th11_ecl_builder.h"
#include "th11/anm.h"
#include "th11/data.h"
#include "th11/enemy/ecl/file.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const TH11_DATA_FILE m_Version = { "th11_0100a.ver", "0100a" };
static uint8_t m_Bytes[4096] = {};
static char *m_Directory = nullptr;

static void M_Write(const char *const name, const size_t size)
{
    Th11Data_WriteFile(m_Directory, name, m_Bytes, size);
}

static void M_Mount(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th11Data_WriteArchive(m_Directory, &m_Version, 1);
}

static RESULT M_Load(void)
{
    CHECK(Result_Log(Th11Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    return EnemyEcl_Load(1);
}

static void M_Teardown(void)
{
    EnemyEcl_Free();
    GfxRecorder_Stop();
    Th11Data_Unmount();
    Mem_Free(m_Directory);
}

static TH11_ECL_INSTR M_Call(const int16_t opcode, const char *const name)
{
    TH11_ECL_INSTR instr = { .opcode = opcode, .arg_count = 1 };
    instr.word_count = Th11Ecl_PutName(instr.words, name);
    return instr;
}

TEST(no_program_has_no_subroutines_or_selected_anm_before_load_and_after_free)
{
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    CHECK_EQ_INT(EnemyEcl_FindSub("main"), -1);
    CHECK_EQ_INT(EnemyEcl_GetAnmSlot(0), -1);
    CHECK_EQ_INT(EnemyEcl_GetAnmSlot(1), -1);
    M_Mount("empty_state");
    const TH11_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
    const TH11_ECL_SUB subs[] = { { "main", body, 1 } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_GetAnmSlot(0), ECL_ANM_SLOT_BULLET);
    CHECK_EQ_INT(EnemyEcl_FindSub("main"), 0);
    EnemyEcl_Free();
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    CHECK_EQ_INT(EnemyEcl_FindSub("main"), -1);
    CHECK_EQ_INT(EnemyEcl_GetAnmSlot(0), -1);
    CHECK_EQ_INT(EnemyEcl_GetAnmSlot(1), -1);
    M_Teardown();
}

TEST(loads_subs_of_included_files_sorted_by_name)
{
    M_Mount("sorted");
    const TH11_ECL_INSTR called[] = {
        { .opcode = ECL_OP_STACK_ALLOC, .word_count = 1 },
        { .opcode = ECL_OP_RETURN },
    };
    const TH11_ECL_SUB included[] = {
        { "zeta", called, 2 },
        { "beta", called, 2 },
    };
    M_Write(
        "inc.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, included, 2));
    const TH11_ECL_INSTR main[] = {
        M_Call(ECL_OP_CALL, "zeta"),
        { .opcode = ECL_OP_JUMP, .word_count = 2, .words = { { -1 } } },
    };
    const char *const includes[] = { "inc.ecl" };
    const TH11_ECL_SUB subs[] = { { "main", main, 2 } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), includes, 1, subs, 1));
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
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 32.0f, 32.0f);
    AnmBuilder_WriteFile(&builder, m_Directory, "first.anm");
    AnmBuilder_WriteFile(&builder, m_Directory, "second.anm");
    const TH11_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
    const TH11_ECL_SUB included[] = { { "inc", body, 1 } };
    const char *const included_anms[] = { "first.anm" };
    M_Write(
        "inc.ecl",
        Th11Ecl_BuildListing(
            m_Bytes, sizeof(m_Bytes), included_anms, 1, nullptr, 0, included,
            1));
    const char *const anms[] = { "first.anm", "second.anm" };
    const char *const includes[] = { "inc.ecl" };
    const TH11_ECL_SUB subs[] = { { "main", body, 1 } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_BuildListing(
            m_Bytes, sizeof(m_Bytes), anms, 2, includes, 1, subs, 1));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    const int32_t second = EnemyEcl_GetAnmSlot(2);
    CHECK_EQ_INT(second, ECL_ANM_SLOT_FIRST_LISTED + 1);
    CHECK(Anm_GetFile(second) != nullptr);
    CHECK(Result_Log(
        Anm_Load(ECL_ANM_SLOT_BULLET, "first.anm"), LOG_LEVEL_ERROR));
    EnemyEcl_Free();
    // The next stage loads its own file into the slot; bullets belong to
    // their owner rather than to the program's extension list.
    CHECK(Anm_GetFile(second) == nullptr);
    CHECK(Anm_GetFile(ECL_ANM_SLOT_BULLET) != nullptr);
    Anm_Free(ECL_ANM_SLOT_BULLET);
    M_Teardown();
}

static void M_CheckFails(
    const char *const case_name, const TH11_ECL_INSTR *const instrs,
    const int32_t count)
{
    M_Mount(case_name);
    const TH11_ECL_SUB subs[] = { { "main", instrs, count } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    const RESULT result = M_Load();
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    M_Teardown();
}

TEST(retains_host_instruction_words_and_masks_without_guessing_a_handler)
{
    M_Mount("opaque");
    const TH11_ECL_INSTR body[] = {
        {
            .opcode = 0x1e0,
            .param_mask = 5,
            .rank_mask = 9,
            .arg_count = 2,
            .word_count = 3,
            .words = { { 123 }, { -7 }, { 99 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    const TH11_ECL_SUB subs[] = { { "main", body, 2 } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    const ECL_INSTR *const instr = EnemyEcl_GetInstr(EnemyEcl_GetSub(0)->first);
    CHECK_EQ_INT(instr->opcode, 0x1e0);
    CHECK_EQ_INT(instr->param_mask, 5);
    CHECK_EQ_INT(instr->rank_mask, 9);
    CHECK_EQ_INT(instr->arg_count, 2);
    CHECK_EQ_INT(instr->word_count, 3);
    CHECK_EQ_INT(instr->args[1].i, -7);
    M_Teardown();
}

TEST(an_included_library_can_name_a_subroutine_supplied_by_its_caller)
{
    M_Mount("external_name");
    const TH11_ECL_INSTR body[] = {
        M_Call(ECL_OP_CALL, "external"),
        { .opcode = ECL_OP_RETURN },
    };
    const TH11_ECL_SUB subs[] = { { "library", body, 2 } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_FindSub("external"), -1);
    const ECL_INSTR *const call = EnemyEcl_GetInstr(EnemyEcl_GetSub(0)->first);
    CHECK_EQ_INT(call->target, -1);
    CHECK_EQ_INT(call->args[0].i, 12);
    CHECK_EQ_INT(call->args[1].i, 0x65747865);
    CHECK_EQ_STR((const char *)call->payload + 4, "external");
    M_Teardown();
}

TEST(fails_on_a_jump_out_of_its_sub)
{
    const TH11_ECL_INSTR instrs[] = {
        { .opcode = ECL_OP_JUMP, .word_count = 2, .words = { { 1 } } },
    };
    M_CheckFails("jump", instrs, 1);
}

static void M_PutU32(const size_t at, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        m_Bytes[at + i] = (uint8_t)(value >> (i * 8));
    }
}

static uint32_t M_GetU32(const size_t at)
{
    READER reader;
    Reader_OpenBuffer(&reader, m_Bytes, sizeof(m_Bytes), nullptr);
    Reader_Seek(&reader, at);
    const uint32_t value = Reader_ReadU32(&reader);
    Reader_Close(&reader);
    return value;
}

TEST(jumps_convert_forward_backward_and_conditional_byte_offsets)
{
    M_Mount("jumps");
    const TH11_ECL_INSTR body[] = {
        { .opcode = ECL_OP_NOP },
        {
            .opcode = ECL_OP_JUMP_ZERO,
            .word_count = 2,
            .words = { { 2 }, { 30 } },
        },
        {
            .opcode = ECL_OP_JUMP_NOT_ZERO,
            .word_count = 2,
            .words = { { -2 }, { 40 } },
        },
        { .opcode = ECL_OP_RETURN },
    };
    const TH11_ECL_SUB subs[] = { { "main", body, 4 } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    const ECL_SUB *const sub = EnemyEcl_GetSub(0);
    CHECK_EQ_INT(EnemyEcl_GetInstr(sub->first + 1)->target, sub->first + 3);
    CHECK_EQ_INT(EnemyEcl_GetInstr(sub->first + 2)->target, sub->first);
    CHECK_EQ_INT(EnemyEcl_GetInstr(sub->first + 1)->args[1].i, 30);
    CHECK_EQ_INT(EnemyEcl_GetInstr(sub->first + 4)->time, INT32_MAX);
    M_Teardown();
}

TEST(duplicate_include_names_are_inserted_before_the_existing_name)
{
    M_Mount("duplicates");
    const TH11_ECL_INSTR old[] = { { .opcode = ECL_OP_RETURN, .time = 10 } };
    const TH11_ECL_INSTR newer[] = { { .opcode = ECL_OP_RETURN, .time = 20 } };
    const TH11_ECL_SUB inc[] = { { "same", newer, 1 } };
    M_Write(
        "inc.ecl", Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, inc, 1));
    const char *const includes[] = { "inc.ecl" };
    const TH11_ECL_SUB root[] = { { "same", old, 1 } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), includes, 1, root, 1));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 2);
    const int32_t found = EnemyEcl_FindSub("same");
    CHECK_EQ_INT(found, 0);
    CHECK_EQ_INT(EnemyEcl_GetInstr(EnemyEcl_GetSub(found)->first)->time, 20);
    M_Teardown();
}

TEST(rejects_truncated_headers_tables_names_subs_and_instructions)
{
    for (int32_t mutation = 0; mutation < 9; mutation++) {
        M_Mount("malformed");
        const TH11_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
        const TH11_ECL_SUB subs[] = { { "main", body, 1 } };
        size_t size =
            Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1);
        const uint32_t sub = M_GetU32(0x24);
        if (mutation == 0) {
            size = 0x23;
        }
        if (mutation == 1) {
            M_PutU32(0, 0);
        }
        if (mutation == 2) {
            M_PutU32(4, 2);
        }
        if (mutation == 3) {
            M_PutU32(4, 0xfffc0001);
        }
        if (mutation == 4) {
            M_PutU32(0x24, (uint32_t)size - 4);
        }
        if (mutation == 5) {
            memset(&m_Bytes[0x28], 'x', size - 0x28);
        }
        if (mutation == 6) {
            M_PutU32(0x24, 0x28);
        }
        if (mutation == 7) {
            M_PutU32(sub + 16 + 4, 0x000c000a);
        }
        if (mutation == 8) {
            size--;
        }
        M_Write("stage01.ecl", size);
        const RESULT result = M_Load();
        CHECK(!IS_OK(result));
        Result_Ignore(result);
        CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
        CHECK_EQ_INT(EnemyEcl_GetAnmSlot(0), -1);
        M_Teardown();
    }
}

TEST(rejects_misaligned_jump_and_unterminated_call_name)
{
    for (int32_t mutation = 0; mutation < 2; mutation++) {
        M_Mount("payload");
        TH11_ECL_INSTR body[] = {
            M_Call(ECL_OP_CALL, "main"),
            { .opcode = ECL_OP_RETURN },
        };
        if (mutation == 1) {
            body[0] =
                (TH11_ECL_INSTR) { .opcode = ECL_OP_JUMP, .word_count = 2 };
        }
        const TH11_ECL_SUB subs[] = { { "main", body, 2 } };
        const size_t size =
            Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1);
        const uint32_t first = M_GetU32(0x24) + 16;
        if (mutation == 0) {
            memset(
                &m_Bytes[first + 20], 'x', (size_t)body[0].word_count * 4 - 4);
        } else {
            M_PutU32(first + 16, 1);
        }
        M_Write("stage01.ecl", size);
        const RESULT result = M_Load();
        CHECK(!IS_OK(result));
        Result_Ignore(result);
        M_Teardown();
    }
}

TEST(recursive_includes_fail_and_a_later_load_can_succeed)
{
    M_Mount("cycle");
    const TH11_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
    const TH11_ECL_SUB subs[] = { { "main", body, 1 } };
    const char *const includes[] = { "stage01.ecl" };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), includes, 1, subs, 1));
    const RESULT result = M_Load();
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    CHECK(Result_Log(EnemyEcl_Load(1), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_FindSub("main"), 0);
    EnemyEcl_Free();
    EnemyEcl_Free();
    CHECK_EQ_INT(EnemyEcl_FindSub("main"), -1);
    M_Teardown();
}

TEST(a_missing_include_releases_its_already_loaded_anm)
{
    M_Mount("rollback");
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    AnmBuilder_Add(&builder, 4, 4, "@");
    AnmBuilder_WriteFile(&builder, m_Directory, "effect.anm");
    const char *const anms[] = { "effect.anm" };
    const char *const includes[] = { "absent.ecl" };
    const TH11_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
    const TH11_ECL_SUB subs[] = { { "main", body, 1 } };
    M_Write(
        "stage01.ecl",
        Th11Ecl_BuildListing(
            m_Bytes, sizeof(m_Bytes), anms, 1, includes, 1, subs, 1));
    const RESULT result = M_Load();
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK(Anm_GetFile(ECL_ANM_SLOT_FIRST_LISTED) == nullptr);
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    M_Teardown();
}

TEST(an_empty_root_still_inserts_included_names_in_sorted_order)
{
    M_Mount("empty_root");
    const TH11_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
    const TH11_ECL_SUB subs[] = { { "zeta", body, 1 }, { "beta", body, 1 } };
    M_Write(
        "inc.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 2));
    const char *const includes[] = { "inc.ecl" };
    M_Write(
        "stage01.ecl",
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), includes, 1, nullptr, 0));
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_FindSub("beta"), 0);
    CHECK_EQ_INT(EnemyEcl_FindSub("zeta"), 1);
    M_Teardown();
}

TEST(recognized_extension_chunks_require_their_count_word)
{
    for (int32_t chunk = 0; chunk < 2; chunk++) {
        M_Mount("short_chunk");
        Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, nullptr, 0);
        M_PutU32(0x24, 0x4d494e41);
        size_t size = 0x28;
        if (chunk == 1) {
            M_PutU32(0x28, 0);
            M_PutU32(0x2c, 0x494c4345);
            size = 0x30;
        }
        M_PutU32(4, 1 | (uint32_t)(size - 0x24) << 16);
        M_Write("stage01.ecl", size);
        const RESULT result = M_Load();
        CHECK(!IS_OK(result));
        Result_Ignore(result);
        CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
        M_Teardown();
    }
}

TEST(an_optional_absent_include_chunk_is_not_a_truncated_header)
{
    M_Mount("no_include_chunk");
    Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, nullptr, 0);
    M_PutU32(4, 0x00080001);
    M_PutU32(0x24, 0x4d494e41);
    M_PutU32(0x28, 0);
    M_Write("stage01.ecl", 0x2c);
    CHECK(Result_Log(M_Load(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(EnemyEcl_GetSubCount(), 0);
    M_Teardown();
}

TEST(distinct_subroutine_headers_cannot_overlap_but_aliases_can_share_a_body)
{
    for (int32_t alias = 0; alias < 2; alias++) {
        M_Mount("overlap");
        const TH11_ECL_INSTR body[] = { { .opcode = ECL_OP_RETURN } };
        const TH11_ECL_SUB subs[] = { { "a", body, 1 }, { "b", body, 1 } };
        size_t size =
            Th11Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 2);
        const uint32_t first = M_GetU32(0x24);
        M_PutU32(0x28, first + (alias == 0 ? 4 : 0));
        if (alias != 0) {
            size = first + 32;
        }
        M_Write("stage01.ecl", size);
        const RESULT result = M_Load();
        if (alias == 0) {
            CHECK(!IS_OK(result));
            Result_Ignore(result);
        } else {
            CHECK(Result_Log(result, LOG_LEVEL_ERROR));
            CHECK_EQ_INT(EnemyEcl_GetSubCount(), 2);
            const ECL_INSTR *const a =
                EnemyEcl_GetInstr(EnemyEcl_GetSub(0)->first);
            const ECL_INSTR *const b =
                EnemyEcl_GetInstr(EnemyEcl_GetSub(1)->first);
            CHECK_EQ_INT(a->opcode, ECL_OP_RETURN);
            CHECK_EQ_INT(b->opcode, ECL_OP_RETURN);
            CHECK(a->payload == b->payload);
        }
        M_Teardown();
    }
}

static void M_CheckRetailBatch(const int32_t batch)
{
    READER reader;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&reader), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    int32_t count = 0;
    int32_t loaded = 0;
    int32_t instructions = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const char *const name =
            ArchiveEntry_GetName(Archive_GetEntry(archive, i));
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".ecl") != 0) {
            continue;
        }
        if (count++ % 7 != batch) {
            continue;
        }
        if (!Result_Log(EnemyEcl_LoadFile(name), LOG_LEVEL_ERROR)) {
            TEST_FAIL("cannot load retail ECL %s", name);
            continue;
        }
        CHECK(EnemyEcl_GetSubCount() > 0);
        for (int32_t sub = 0; sub < EnemyEcl_GetSubCount(); sub++) {
            const ECL_SUB *const found = EnemyEcl_GetSub(sub);
            for (int32_t at = 0; at < found->count; at++) {
                const ECL_INSTR *const instr =
                    EnemyEcl_GetInstr(found->first + at);
                CHECK(instr->size >= 16);
                CHECK(instr->word_count == (instr->size - 16) / 4);
                instructions++;
            }
        }
        loaded++;
        EnemyEcl_Free();
    }
    CHECK(count > 0 && loaded > 0);
    printf(
        "ECL batch %d: %d of %d files loaded, %d instructions\n", batch + 1,
        loaded, count, instructions);
    EnemyEcl_Free();
    GfxRecorder_Stop();
    Th11Data_Unmount();
    Archive_Close(archive);
}

TEST(retail_ecl_batch_1_loads)
{
    M_CheckRetailBatch(0);
}

TEST(retail_ecl_batch_2_loads)
{
    M_CheckRetailBatch(1);
}

TEST(retail_ecl_batch_3_loads)
{
    M_CheckRetailBatch(2);
}

TEST(retail_ecl_batch_4_loads)
{
    M_CheckRetailBatch(3);
}

TEST(retail_ecl_batch_5_loads)
{
    M_CheckRetailBatch(4);
}

TEST(retail_ecl_batch_6_loads)
{
    M_CheckRetailBatch(5);
}

TEST(retail_ecl_batch_7_loads)
{
    M_CheckRetailBatch(6);
}
