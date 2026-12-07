#include "tests/test.h"
#include "tests/test_dir.h"
#include "th04/high_scores.h"

#include "pc98/zun/random.h"

#include <string.h>

#define M_SECTION_SIZE 196
#define M_FILE_SIZE 1960

typedef struct {
    VFS_SOURCE base;
    uint8_t *bytes;
    size_t size;
    unsigned writes;
    bool present;
    bool config;
    bool fail_write;
    bool fail_read;
} SCORE_SOURCE;

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    const SCORE_SOURCE *const score = (const SCORE_SOURCE *)source;
    return (score->present && strcmp(path, "gensou.scr") == 0)
        || (score->config && strcmp(path, "config.ini") == 0);
}

static RESULT M_Read(
    void *const user, const size_t offset, void *const out, const size_t size)
{
    const SCORE_SOURCE *const score = user;
    FAIL_IF(score->fail_read, "Injected score read failure");
    memcpy(out, score->bytes + offset, size);
    return OK;
}

static void M_CloseReader(void *user)
{
}

static const READER_SOURCE_FUNCS m_ReaderFunctions = {
    .read_at = M_Read,
    .close = M_CloseReader,
};

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    SCORE_SOURCE *const score = (SCORE_SOURCE *)source;
    Reader_OpenSource(out, &m_ReaderFunctions, score, score->size, path);
    return OK;
}

static RESULT M_Write(
    VFS_SOURCE *const source, const char *const path, const void *const bytes,
    const size_t size)
{
    SCORE_SOURCE *const score = (SCORE_SOURCE *)source;
    score->writes++;
    FAIL_IF(score->fail_write, "Injected score publication failure");
    Mem_Free(score->bytes);
    score->bytes = Mem_Dup(bytes, size);
    score->size = size;
    score->present = true;
    return OK;
}

static void M_Close(VFS_SOURCE *const source)
{
    SCORE_SOURCE *const score = (SCORE_SOURCE *)source;
    Mem_Free(score->bytes);
    score->bytes = nullptr;
}

static const VFS_SOURCE_FUNCS m_ReadOnly = {
    .contains = M_Contains,
    .open = M_Open,
    .close = M_Close,
};

static const VFS_SOURCE_FUNCS m_Writable = {
    .contains = M_Contains,
    .open = M_Open,
    .write = M_Write,
    .close = M_Close,
};

static VFS *M_Files(SCORE_SOURCE *const score, const bool writable)
{
    score->base.funcs = writable ? &m_Writable : &m_ReadOnly;
    score->base.name =
        writable ? "authored user scores" : "authored original scores";
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    Vfs_MountSource(files, "", &score->base, 0);
    return files;
}

static uint32_t M_After(uint32_t seed, const size_t draws)
{
    for (size_t i = 0; i < draws; i++) {
        seed = seed * UINT32_C(0x015a4e35) + 1;
    }
    return seed;
}

static void M_Pattern(SCORE_SOURCE *const source)
{
    source->size = M_FILE_SIZE;
    source->present = true;
    source->bytes = Mem_Alloc(source->size);
    for (size_t section = 0; section < 10; section++) {
        uint8_t *const bytes = source->bytes + section * M_SECTION_SIZE;
        for (size_t i = 4; i < M_SECTION_SIZE; i++) {
            bytes[i] = (uint8_t)(i * 73 + 19);
        }
        bytes[0] = bytes[1] = 0;
        bytes[2] = 0x62;
        bytes[3] = 0x5f;
    }
}

static void M_Begin(
    VFS *const original, VFS *const user, const PROGRAM_KIND program)
{
    CHECK(Result_Log(HighScores_Init(original, user), LOG_LEVEL_ERROR));
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(0x12345678);
    HighScores_BeginProcess(program);
    CHECK_EQ_INT(g_Random->seed, 0x12345678);
}

TEST(packed_names_follow_their_process_section_and_stop_at_its_end)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    original.size = M_FILE_SIZE;
    original.present = true;
    original.bytes = Mem_AllocZ(original.size);
    for (size_t section = 0; section < 10; section++) {
        uint8_t *const row = original.bytes + section * M_SECTION_SIZE;
        memset(row + 4, 0x81, M_SECTION_SIZE - 4);
        if (section == 2) {
            row[195] = 0;
        } else if (section == 7) {
            row[94] = 0;
        }
        uint16_t checksum = 0;
        for (size_t i = 4; i < M_SECTION_SIZE; i++) {
            checksum += row[i];
        }
        row[2] = checksum;
        row[3] = checksum >> 8;
        uint8_t feedback = 0;
        for (size_t i = M_SECTION_SIZE; i-- > 4;) {
            row[i] -= feedback;
            feedback = (row[i] >> 3) | (row[i] << 5);
        }
    }
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_OPENING);
    bool recreated;
    CHECK(Result_Ignore(HighScores_LoadRanking(2, &recreated)));
    CHECK(!recreated);
    const HIGH_SCORES before = *g_HighScores;
    const RANDOM_STATE random = *g_Random;
    uint8_t name[HIGH_SCORES_SECTION_SIZE];
    size_t length;
    CHECK(Result_Ignore(
        HighScores_GetRankingName(CHARACTER_REIMU, 9, name, &length)));
    CHECK_EQ_INT(length, 110);
    CHECK_EQ_INT(name[0], 0x81);
    CHECK_EQ_INT(name[109], 0x81);
    CHECK_EQ_INT(name[110], 0);
    CHECK(Result_Ignore(
        HighScores_GetRankingName(CHARACTER_MARISA, 9, name, &length)));
    CHECK_EQ_INT(length, 9);
    CHECK_EQ_INT(memcmp(g_HighScores, &before, sizeof(before)), 0);
    CHECK_EQ_INT(memcmp(g_Random, &random, sizeof(random)), 0);
    CHECK_EQ_INT(user.writes, 0);
    CHECK(Result_Ignore(HighScores_LoadRanking(1, &recreated)));
    CHECK(!Result_Ignore(
        HighScores_GetRankingName(CHARACTER_REIMU, 9, name, &length)));
    CHECK_EQ_INT(length, 0);
    CHECK_EQ_INT(name[0], 0);
    CHECK_EQ_INT(user.writes, 0);
    for (PROGRAM_KIND program = PROGRAM_MAIN; program <= PROGRAM_ENDING;
         program++) {
        HighScores_EndProcess();
        HighScores_BeginProcess(program);
        CHECK(Result_Ignore(
            HighScores_LoadSection(CHARACTER_REIMU, 2, &recreated)));
        CHECK(!recreated);
        CHECK(Result_Ignore(HighScores_GetSectionName(9, name, &length)));
        CHECK_EQ_INT(length, 110);
        CHECK_EQ_INT(name[110], 0);
        CHECK(Result_Ignore(
            HighScores_LoadSection(CHARACTER_MARISA, 2, &recreated)));
        const HIGH_SCORES selected = *g_HighScores;
        const RANDOM_STATE seed = *g_Random;
        CHECK(Result_Ignore(HighScores_GetSectionName(9, name, &length)));
        CHECK_EQ_INT(length, 9);
        CHECK_EQ_INT(name[9], 0);
        CHECK_EQ_INT(memcmp(g_HighScores, &selected, sizeof(selected)), 0);
        CHECK_EQ_INT(memcmp(g_Random, &seed, sizeof(seed)), 0);
        CHECK(Result_Ignore(
            HighScores_LoadSection(CHARACTER_REIMU, 1, &recreated)));
        CHECK(!Result_Ignore(HighScores_GetSectionName(9, name, &length)));
        CHECK_EQ_INT(length, 0);
        CHECK_EQ_INT(name[0], 0);
        CHECK_EQ_INT(user.writes, 0);
    }
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(fresh_profiles_recreate_ten_sections_with_their_exact_rng_draws)
{
    for (PROGRAM_KIND program = PROGRAM_OPENING; program <= PROGRAM_ENDING;
         program++) {
        SCORE_SOURCE original = {};
        SCORE_SOURCE user = {};
        VFS *const data = M_Files(&original, false);
        VFS *const native = M_Files(&user, true);
        M_Begin(data, native, program);
        CHECK_EQ_INT(user.writes, 0);
        bool recreated = false;
        CHECK(Result_Ignore(
            program == PROGRAM_OPENING
                ? HighScores_LoadRanking(3, &recreated)
                : HighScores_LoadSection(CHARACTER_MARISA, 3, &recreated)));
        CHECK(recreated);
        CHECK_EQ_INT(user.writes, 1);
        CHECK_EQ_INT(user.size, M_FILE_SIZE);
        CHECK_EQ_INT(original.writes, 0);
        CHECK_EQ_INT(
            g_Random->seed,
            M_After(0x12345678, program == PROGRAM_MAIN ? 10 : 20));
        CHECK_EQ_INT(g_HighScores->first.scores[0][5], 0xa1);
        CHECK_EQ_INT(g_HighScores->first.scores[1][4], 0xa9);
        CHECK_EQ_INT(g_HighScores->first.stages[9], 0xa1);
        CHECK_EQ_INT(g_HighScores->first.cleared, 25);
        CHECK_EQ_INT(g_HighScores->first.names[9][7], 0xc4);
        CHECK_EQ_INT(g_HighScores->first.names[9][8], 0);
        const uint32_t seed = g_Random->seed;
        HighScores_EndProcess();
        HighScores_BeginProcess(program);
        CHECK(Result_Ignore(
            program == PROGRAM_OPENING
                ? HighScores_LoadRanking(3, &recreated)
                : HighScores_LoadSection(CHARACTER_MARISA, 3, &recreated)));
        CHECK(!recreated);
        CHECK_EQ_INT(g_Random->seed, seed);
        CHECK_EQ_INT(user.writes, 1);
        HighScores_Shutdown();
        Vfs_Destroy(data);
        Vfs_Destroy(native);
    }
}

TEST(main_saves_only_its_selection_and_maine_rekeys_all_ten)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_MAIN);
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_MARISA, 2, &recreated)));
    uint8_t before[M_FILE_SIZE];
    memcpy(before, user.bytes, sizeof(before));
    const uint32_t seed = g_Random->seed;
    HighScores_SetName(0, 0, 0xad);
    CHECK(Result_Ignore(HighScores_SaveSection()));
    CHECK_EQ_INT(g_Random->seed, M_After(seed, 1));
    CHECK(memcmp(before, user.bytes, 7 * M_SECTION_SIZE) == 0);
    CHECK(
        memcmp(
            before + 8 * M_SECTION_SIZE, user.bytes + 8 * M_SECTION_SIZE,
            2 * M_SECTION_SIZE)
        == 0);
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_MARISA, 2, &recreated)));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xad);
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_ENDING);
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 1, &recreated)));
    HighScores_SetName(0, 0, 0xae);
    memcpy(before, user.bytes, sizeof(before));
    const uint32_t ending_seed = g_Random->seed;
    CHECK(Result_Ignore(HighScores_SaveSection()));
    CHECK_EQ_INT(g_Random->seed, M_After(ending_seed, 22));
    for (size_t i = 0; i < 10; i++) {
        CHECK(
            memcmp(
                before + i * M_SECTION_SIZE, user.bytes + i * M_SECTION_SIZE, 2)
            != 0);
    }
    CHECK_EQ_INT(g_HighScores->first.keys[0], user.bytes[9 * M_SECTION_SIZE]);
    CHECK_EQ_INT(
        g_HighScores->first.keys[1], user.bytes[9 * M_SECTION_SIZE + 1]);
    CHECK_EQ_INT(
        g_HighScores->first.names[0][0], user.bytes[9 * M_SECTION_SIZE + 4]);
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 1, &recreated)));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xae);
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_MARISA, 2, &recreated)));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xad);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(op_first_checksum_is_word_strict_and_other_checks_ignore_its_high_byte)
{
    for (size_t column = 0; column < 2; column++) {
        SCORE_SOURCE original = {};
        SCORE_SOURCE user = {};
        VFS *const data = M_Files(&original, false);
        VFS *const native = M_Files(&user, true);
        M_Begin(data, native, PROGRAM_MAIN);
        bool recreated;
        CHECK(Result_Ignore(
            HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
        HighScores_Shutdown();
        user.bytes[column * 5 * M_SECTION_SIZE + 3] ^= 0x80;
        M_Begin(data, native, PROGRAM_MAIN);
        CHECK(Result_Ignore(HighScores_LoadSection(
            column == 0 ? CHARACTER_REIMU : CHARACTER_MARISA, 0, &recreated)));
        CHECK(!recreated);
        HighScores_EndProcess();
        HighScores_BeginProcess(PROGRAM_OPENING);
        const uint32_t seed = g_Random->seed;
        CHECK(Result_Ignore(HighScores_LoadRanking(0, &recreated)));
        CHECK_EQ_INT(recreated, column == 0);
        CHECK_EQ_INT(g_Random->seed, column == 0 ? M_After(seed, 20) : seed);
        HighScores_Shutdown();
        Vfs_Destroy(data);
        Vfs_Destroy(native);
    }
}

TEST(equal_scores_insert_first_and_continue_entries_obey_turbo_and_extra_stage)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_MAIN);
    const uint8_t digits[8] = {
        0, 0, 0, 0, 9, 0, 0, 0,
    };
    CHECK(Result_Ignore(HighScores_SaveContinue(
        CHARACTER_REIMU, 1, STAGE_EXTRA, false, digits)));
    CHECK_EQ_INT(user.writes, 1);
    CHECK(Result_Ignore(HighScores_SaveContinue(
        CHARACTER_REIMU, 1, STAGE_EXTRA, true, digits)));
    CHECK_EQ_INT(user.writes, 2);
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 1, &recreated)));
    CHECK_EQ_INT(g_HighScores->first.names[1][0], 0xac);
    CHECK_EQ_INT(g_HighScores->first.names[1][7], 0xae);
    CHECK_EQ_INT(g_HighScores->first.stages[1], 0xa1);
    const uint8_t place =
        HighScores_InsertScore(digits, STAGE_SIX, END_SEQUENCE_GOOD);
    CHECK_EQ_INT(place, 1);
    CHECK_EQ_INT(g_HighScores->first.stages[1], 0xe9);
    CHECK_EQ_INT(g_HighScores->first.names[2][0], 0xac);
    const HIGH_SCORE_SECTION before = g_HighScores->first;
    const uint8_t zero[8] = {};
    CHECK_EQ_INT(
        HighScores_InsertScore(zero, STAGE_ONE, END_SEQUENCE_SCORE),
        HIGH_SCORES_NO_ENTRY);
    CHECK(memcmp(&before, &g_HighScores->first, sizeof(before)) == 0);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(clear_scan_ignores_invalid_masks_and_easy_but_retains_extra_rank)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_ENDING);
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    HighScores_MarkCleared(SHOT_A);
    HighScores_MarkCleared(SHOT_B);
    CHECK(Result_Ignore(HighScores_SaveSection()));
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_MARISA, 4, &recreated)));
    HighScores_MarkCleared(SHOT_B);
    CHECK(Result_Ignore(HighScores_SaveSection()));
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_OPENING);
    CHECK(Result_Ignore(HighScores_ReadClearData()));
    CHECK_EQ_INT(g_HighScores->cleared[CHARACTER_REIMU][0], 3);
    CHECK_EQ_INT(g_HighScores->cleared[CHARACTER_REIMU][1], 0);
    CHECK_EQ_INT(g_HighScores->cleared[CHARACTER_MARISA][4], 2);
    CHECK_EQ_INT(g_HighScores->extra_unlocked, 2);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(original_fallback_survives_native_config_without_eager_publication)
{
    SCORE_SOURCE original = {
        .size = M_FILE_SIZE + 7,
        .present = true,
    };
    original.bytes = Mem_AllocZ(original.size);
    memset(original.bytes + M_FILE_SIZE, 0x5a, 7);
    SCORE_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    for (size_t launch = 0; launch < 2; launch++) {
        M_Begin(data, native, PROGRAM_MAIN);
        uint8_t high[8];
        CHECK(Result_Ignore(HighScores_LoadTop(CHARACTER_REIMU, 0, high)));
        CHECK_EQ_INT(high[0], 0x60);
        CHECK_EQ_INT(user.writes, 0);
        CHECK(!user.present);
        HighScores_Shutdown();
        user.config = true;
    }
    M_Begin(data, native, PROGRAM_MAIN);
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    CHECK(!recreated);
    HighScores_SetName(0, 0, 0xc4);
    CHECK(Result_Ignore(HighScores_SaveSection()));
    CHECK_EQ_INT(user.size, M_FILE_SIZE + 7);
    CHECK(
        memcmp(user.bytes + M_FILE_SIZE, original.bytes + M_FILE_SIZE, 7) == 0);
    CHECK_EQ_INT(original.bytes[4], 0);
    CHECK_EQ_INT(original.writes, 0);
    HighScores_Shutdown();
    original.bytes[2] ^= 1;
    M_Begin(data, native, PROGRAM_MAIN);
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    CHECK(!recreated);
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xc4);
    CHECK_EQ_INT(user.writes, 1);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(short_native_file_wins_over_original_and_read_failures_allow_retry)
{
    SCORE_SOURCE original = {
        .size = M_FILE_SIZE,
        .present = true,
    };
    original.bytes = Mem_AllocZ(original.size);
    SCORE_SOURCE user = {
        .size = M_FILE_SIZE - 1,
        .present = true,
        .fail_read = true,
    };
    user.bytes = Mem_AllocZ(user.size);
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    CHECK(!Result_Ignore(HighScores_Init(data, native)));
    HighScores_Shutdown();
    user.fail_read = false;
    M_Begin(data, native, PROGRAM_MAIN);
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    CHECK(recreated);
    CHECK_EQ_INT(user.size, M_FILE_SIZE);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(publication_failure_preserves_disk_and_latches_consumed_rng_and_work)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_ENDING);
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    uint8_t disk[M_FILE_SIZE];
    memcpy(disk, user.bytes, sizeof(disk));
    HighScores_SetName(0, 0, 0xad);
    const uint32_t seed = g_Random->seed;
    user.fail_write = true;
    CHECK(!Result_Ignore(HighScores_SaveSection()));
    CHECK_EQ_INT(g_Random->seed, M_After(seed, 22));
    CHECK(memcmp(disk, user.bytes, sizeof(disk)) == 0);
    const HIGH_SCORE_SECTION work = g_HighScores->first;
    CHECK(!Result_Ignore(HighScores_SaveSection()));
    CHECK(
        !Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    CHECK_EQ_INT(g_Random->seed, M_After(seed, 22));
    CHECK(memcmp(&work, &g_HighScores->first, sizeof(work)) == 0);
    CHECK_EQ_INT(user.writes, 2);
    HighScores_Shutdown();
    user.fail_write = false;
    M_Begin(data, native, PROGRAM_ENDING);
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xc4);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(failed_recreation_consumes_its_rng_once_and_keeps_the_user_file_absent)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {
        .fail_write = true,
    };
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_OPENING);
    bool recreated = false;
    CHECK(!Result_Ignore(HighScores_LoadRanking(0, &recreated)));
    CHECK(!recreated);
    CHECK(!user.present);
    CHECK_EQ_INT(g_Random->seed, M_After(0x12345678, 20));
    CHECK_EQ_INT(user.writes, 1);
    CHECK(!Result_Ignore(HighScores_ReadClearData()));
    CHECK_EQ_INT(user.writes, 1);
    CHECK_EQ_INT(g_Random->seed, M_After(0x12345678, 20));
    HighScores_Shutdown();
    user.fail_write = false;
    M_Begin(data, native, PROGRAM_OPENING);
    CHECK(Result_Ignore(HighScores_LoadRanking(0, &recreated)));
    CHECK(recreated);
    CHECK(user.present);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(native_files_round_trip_and_corruption_recreates_only_the_user_store)
{
    char *const directory = TestDir_Prepare("scores");
    SCORE_SOURCE original = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(native, "", directory, 0, true)));
    M_Begin(data, native, PROGRAM_ENDING);
    CHECK(!Vfs_Exists(native, "GENSOU.SCR"));
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_MARISA, 3, &recreated)));
    HighScores_SetName(0, 0, 0xad);
    HighScores_MarkCleared(SHOT_B);
    CHECK(Result_Ignore(HighScores_SaveSection()));
    HighScores_Shutdown();
    M_Begin(data, native, PROGRAM_OPENING);
    CHECK(Result_Ignore(HighScores_LoadRanking(3, &recreated)));
    CHECK(!recreated);
    CHECK_EQ_INT(g_HighScores->second.names[0][0], 0xad);
    CHECK_EQ_INT(g_HighScores->second.cleared, 2);
    HighScores_Shutdown();
    READER reader;
    CHECK(Result_Ignore(Vfs_Open(native, "GENSOU.SCR", VFS_STREAM, &reader)));
    uint8_t bytes[M_FILE_SIZE];
    Reader_ReadBytes(&reader, bytes, sizeof(bytes));
    CHECK(Result_Ignore(Reader_Result(&reader)));
    Reader_Close(&reader);
    bytes[2] ^= 1;
    CHECK(Result_Ignore(Vfs_Write(native, "GENSOU.SCR", bytes, sizeof(bytes))));
    M_Begin(data, native, PROGRAM_OPENING);
    CHECK(Result_Ignore(HighScores_LoadRanking(0, &recreated)));
    CHECK(recreated);
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xc4);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
    Mem_Free(directory);
}

TEST(signed_digit_insertion_retains_distinct_terminators_and_unused_payload)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    M_Pattern(&user);
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_ENDING);
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    CHECK(!recreated);
    const uint8_t digits[8] = {
        0, 0, 0, 0, 0, 0, 0, 69,
    };
    CHECK_EQ_INT(
        HighScores_InsertScore(digits, STAGE_FIVE, END_SEQUENCE_IN_GAME), 8);
    const uint8_t terminators[] = {
        152, 59, 254, 161, 68, 7, 170, 109, 17, 212,
    };
    const uint8_t unused[] = {
        233, 91, 206, 32, 146, 4, 86, 200, 58, 174,
    };
    for (size_t row = 0; row < HIGH_SCORES_PLACES; row++) {
        CHECK_EQ_INT(g_HighScores->first.names[row][8], terminators[row]);
        CHECK_EQ_INT(g_HighScores->first.unused[row], unused[row]);
    }
    CHECK_EQ_INT(g_HighScores->first.reserved, 98);
    CHECK_EQ_INT(g_HighScores->first.stages[8], 0xa5);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(op_recreation_repeatedly_decodes_second_and_preserves_unused_first_bytes)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    M_Pattern(&user);
    user.bytes[2] ^= 1;
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_OPENING);
    bool recreated;
    CHECK(Result_Ignore(HighScores_LoadRanking(0, &recreated)));
    CHECK(recreated);
    CHECK_EQ_INT(g_HighScores->first.reserved, 98);
    const uint8_t unused[] = {
        233, 91, 206, 32, 146, 4, 86, 200, 58, 174,
    };
    for (size_t row = 0; row < HIGH_SCORES_PLACES; row++) {
        CHECK_EQ_INT(g_HighScores->first.unused[row], unused[row]);
    }
    CHECK_EQ_INT(g_HighScores->second.keys[0], 0);
    CHECK_EQ_INT(g_HighScores->second.checksum, 0x5f62);
    CHECK(g_HighScores->second.reserved != 98);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(maine_rekeys_unselected_corruption_and_op_scan_retains_prior_clear_masks)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    M_Pattern(&user);
    user.bytes[2] ^= 1;
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_Begin(data, native, PROGRAM_ENDING);
    bool recreated;
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_MARISA, 2, &recreated)));
    CHECK(!recreated);
    HighScores_MarkCleared(SHOT_A);
    CHECK(Result_Ignore(HighScores_SaveSection()));
    CHECK(
        Result_Ignore(HighScores_LoadSection(CHARACTER_REIMU, 0, &recreated)));
    CHECK(!recreated);
    CHECK_EQ_INT(g_HighScores->first.reserved, 98);
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_OPENING);
    CHECK(Result_Ignore(HighScores_ReadClearData()));
    CHECK_EQ_INT(g_HighScores->cleared[CHARACTER_MARISA][2], 1);
    CHECK_EQ_INT(g_HighScores->extra_unlocked, 1);
    HighScores_Shutdown();
    user.bytes[4 * M_SECTION_SIZE + 2] ^= 1;
    M_Begin(data, native, PROGRAM_OPENING);
    CHECK(Result_Ignore(HighScores_ReadClearData()));
    CHECK_EQ_INT(g_HighScores->cleared[CHARACTER_MARISA][2], 1);
    CHECK_EQ_INT(g_HighScores->extra_unlocked, 1);
    CHECK_EQ_INT(g_HighScores->cleared[CHARACTER_MARISA][4], 0);
    HighScores_Shutdown();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}
