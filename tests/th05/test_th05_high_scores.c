#include "tests/host_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "th05/high_scores.h"

#include "pc98/zun/random.h"

#include <string.h>

#define M_SECTION_SIZE 96
#define M_FILE_SIZE 1920

static VFS *m_OriginalFiles;
static VFS *m_UserFiles;

static VFS *M_GetFiles(void)
{
    return m_OriginalFiles;
}

static VFS *M_GetUserFiles(void)
{
    return m_UserFiles;
}

static RESULT M_Load(VFS *const original, VFS *const user)
{
    m_OriginalFiles = original;
    m_UserFiles = user;
    return HighScores_Load();
}

static void M_Flush(void)
{
    CHECK(Result_Log(HighScores_FlushSaves(), LOG_LEVEL_ERROR));
}

static bool M_LoadList(const CHARACTER character, const uint8_t rank)
{
    const bool recreated = HighScores_LoadList(character, rank);
    M_Flush();
    return recreated;
}

static void M_ReadClearData(void)
{
    HighScores_ReadClearData();
    M_Flush();
}

static void M_Save(void)
{
    HighScores_QueueSave();
    M_Flush();
}

typedef struct {
    VFS_SOURCE base;
    uint8_t *bytes;
    size_t size;
    unsigned writes;
    bool present;
} SCORE_SOURCE;

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    const SCORE_SOURCE *const score = (const SCORE_SOURCE *)source;
    return score->present && strcmp(path, "gensou.scr") == 0;
}

static RESULT M_Read(
    void *const user, const size_t offset, void *const out, const size_t size)
{
    const SCORE_SOURCE *const score = user;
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

static void M_Begin(
    VFS *const original, VFS *const user, const PROGRAM_KIND program)
{
    CHECK(Result_Log(M_Load(original, user), LOG_LEVEL_ERROR));
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    Random_Seed(0x12345678);
    HighScores_BeginProcess(program);
}

// Starts program over a fresh file that OP recreated.
static void M_BeginRecreated(
    VFS *const original, VFS *const user, const PROGRAM_KIND program)
{
    M_Begin(original, user, PROGRAM_OPENING);
    CHECK(M_LoadList(CHARACTER_REIMU, 0));
    HighScores_EndProcess();
    HighScores_BeginProcess(program);
}

static uint16_t M_PayloadSum(const HIGH_SCORE_LIST *const list)
{
    HIGH_SCORE_FILE file = {};
    Saves_WriteList(&file, 0, list);
    uint16_t sum = 0;
    for (size_t i = 4; i < M_SECTION_SIZE; i++) {
        sum = (uint16_t)(sum + file.bytes[i]);
    }
    Saves_FreeHighScores(&file);
    return sum;
}

TEST(lists_round_trip_in_their_stored_layout_and_reject_bad_checksums)
{
    HIGH_SCORE_LIST plain = {};
    Saves_ResetList(&plain);
    plain.unused = 0x5a;
    HIGH_SCORE_FILE file = {};
    Saves_WriteList(&file, 0, &plain);
    CHECK_EQ_INT(file.size, M_SECTION_SIZE);
    CHECK_EQ_INT(file.bytes[4], 0xc4);
    CHECK_EQ_INT(file.bytes[12], 0);
    CHECK_EQ_INT(file.bytes[49 + 6], 0xa1);
    CHECK_EQ_INT(file.bytes[49 + 8 + 5], 0xa8);
    CHECK_EQ_INT(file.bytes[89], 0xa6);
    CHECK_EQ_INT(file.bytes[93], 0xa2);
    CHECK_EQ_INT(file.bytes[94], HIGH_SCORE_NOT_CLEARED);
    CHECK_EQ_INT(file.bytes[95], 0x5a);
    HIGH_SCORE_LIST encoded = plain;
    Saves_EncodeList(&encoded, 0x37, 0x91);
    CHECK_EQ_INT(encoded.keys[0], 0x37);
    CHECK_EQ_INT(encoded.keys[1], 0x91);
    CHECK_EQ_INT(encoded.checksum, M_PayloadSum(&plain));
    CHECK(memcmp(encoded.names, plain.names, sizeof(plain.names)) != 0);
    Saves_WriteList(&file, 3, &encoded);
    CHECK_EQ_INT(file.size, 4 * M_SECTION_SIZE);
    CHECK_EQ_INT(file.bytes[3 * M_SECTION_SIZE], 0x37);
    HIGH_SCORE_LIST read = {};
    Saves_ReadList(&file, 3, &read);
    CHECK_EQ_INT(Saves_DecodeList(&read), 0);
    CHECK(memcmp(read.names, plain.names, sizeof(plain.names)) == 0);
    CHECK(memcmp(read.scores, plain.scores, sizeof(plain.scores)) == 0);
    CHECK(memcmp(read.stages, plain.stages, sizeof(plain.stages)) == 0);
    CHECK_EQ_INT(read.cleared, plain.cleared);
    CHECK_EQ_INT(read.unused, 0x5a);
    file.bytes[3 * M_SECTION_SIZE + 50] ^= 1;
    Saves_ReadList(&file, 3, &read);
    CHECK(Saves_DecodeList(&read) != 0);
    uint8_t name[HIGH_SCORE_LIST_BYTES];
    size_t length = 0;
    CHECK(Result_Log(Saves_GetName(&plain, 4, name, &length), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(length, HIGH_SCORE_NAME_LENGTH);
    Saves_FreeHighScores(&file);
}

TEST(fresh_profiles_recreate_twenty_lists_with_their_exact_rng_draws)
{
    for (PROGRAM_KIND program = PROGRAM_OPENING; program <= PROGRAM_ENDING;
         program++) {
        SCORE_SOURCE original = {};
        SCORE_SOURCE user = {};
        VFS *const data = M_Files(&original, false);
        VFS *const native = M_Files(&user, true);
        M_Begin(data, native, program);
        const bool recreated = M_LoadList(CHARACTER_MIMA, 2);
        CHECK_EQ_INT(recreated, program != PROGRAM_MAIN);
        if (program == PROGRAM_MAIN) {
            CHECK_EQ_INT(user.writes, 0);
            CHECK_EQ_INT(g_Random->seed, 0x12345678);
            CHECK_EQ_INT(g_HighScores->first.stages[0], 0);
            HighScores_Free();
            Vfs_Destroy(data);
            Vfs_Destroy(native);
            continue;
        }
        CHECK_EQ_INT(user.writes, 1);
        CHECK_EQ_INT(user.size, M_FILE_SIZE);
        CHECK_EQ_INT(original.writes, 0);
        CHECK_EQ_INT(g_Random->seed, M_After(0x12345678, 40));
        // first holds the last list: Yuuka's Extra.
        const HIGH_SCORE_LIST *const list = &g_HighScores->first;
        const uint8_t extra_stage = program == PROGRAM_OPENING ? 0xa1 : 0xa2;
        CHECK_EQ_INT(list->stages[4], extra_stage);
        CHECK_EQ_INT(list->scores[0][6], 0xa1);
        CHECK_EQ_INT(list->scores[1][5], 0xa8);
        CHECK_EQ_INT(list->scores[4][5], 0xa2);
        CHECK_EQ_INT(list->cleared, HIGH_SCORE_NOT_CLEARED);
        CHECK_EQ_INT(list->names[4][7], 0xc4);
        CHECK_EQ_INT(list->names[4][8], 0);
        const uint32_t seed = g_Random->seed;
        HighScores_EndProcess();
        HighScores_BeginProcess(program);
        CHECK(!M_LoadList(CHARACTER_MIMA, 2));
        CHECK_EQ_INT(g_HighScores->first.stages[0], 0xa6);
        CHECK_EQ_INT(g_HighScores->first.stages[4], 0xa2);
        CHECK(!M_LoadList(CHARACTER_MIMA, HIGH_SCORE_RANK_EXTRA));
        CHECK_EQ_INT(g_HighScores->first.stages[4], extra_stage);
        CHECK_EQ_INT(g_Random->seed, seed);
        CHECK_EQ_INT(user.writes, 1);
        HighScores_Free();
        Vfs_Destroy(data);
        Vfs_Destroy(native);
    }
}

TEST(op_checks_the_checksum_word_maine_its_low_byte_and_main_nothing)
{
    for (size_t byte = 2; byte <= 3; byte++) {
        for (PROGRAM_KIND program = PROGRAM_OPENING; program <= PROGRAM_ENDING;
             program++) {
            SCORE_SOURCE original = {};
            SCORE_SOURCE user = {};
            VFS *const data = M_Files(&original, false);
            VFS *const native = M_Files(&user, true);
            M_BeginRecreated(data, native, PROGRAM_OPENING);
            HighScores_Free();
            user.bytes[byte] ^= 0x80;
            M_Begin(data, native, program);
            const bool rejected = program == PROGRAM_OPENING
                || (program == PROGRAM_ENDING && byte == 2);
            CHECK_EQ_INT(M_LoadList(CHARACTER_REIMU, 0), rejected);
            const size_t draws = rejected ? 40 : 0;
            CHECK_EQ_INT(g_Random->seed, M_After(0x12345678, draws));
            HighScores_Free();
            Vfs_Destroy(data);
            Vfs_Destroy(native);
        }
    }
}

TEST(main_saves_only_its_list_and_maine_rekeys_all_twenty)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_BeginRecreated(data, native, PROGRAM_MAIN);
    M_LoadList(CHARACTER_MARISA, 2);
    uint8_t before[M_FILE_SIZE];
    memcpy(before, user.bytes, sizeof(before));
    const uint32_t seed = g_Random->seed;
    HighScores_Edit()->first.names[0][0] = 0xad;
    M_Save();
    CHECK_EQ_INT(g_Random->seed, M_After(seed, 1));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xad);
    const size_t marisa = 7 * M_SECTION_SIZE;
    CHECK(memcmp(before, user.bytes, marisa) == 0);
    CHECK(memcmp(before + marisa, user.bytes + marisa, M_SECTION_SIZE) != 0);
    const size_t after = marisa + M_SECTION_SIZE;
    CHECK(memcmp(before + after, user.bytes + after, M_FILE_SIZE - after) == 0);
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_ENDING);
    CHECK(!M_LoadList(CHARACTER_MARISA, 2));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xad);
    M_LoadList(CHARACTER_REIMU, 1);
    HighScores_Edit()->first.names[0][0] = 0xae;
    memcpy(before, user.bytes, sizeof(before));
    const uint32_t ending_seed = g_Random->seed;
    M_Save();
    CHECK_EQ_INT(g_Random->seed, M_After(ending_seed, 42));
    for (size_t i = 0; i < 20; i++) {
        const size_t offset = i * M_SECTION_SIZE;
        CHECK(memcmp(before + offset, user.bytes + offset, 2) != 0);
    }
    const size_t last = 19 * M_SECTION_SIZE;
    CHECK_EQ_INT(g_HighScores->first.keys[0], user.bytes[last]);
    CHECK_EQ_INT(g_HighScores->first.names[0][0], user.bytes[last + 4]);
    CHECK(!M_LoadList(CHARACTER_REIMU, 1));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xae);
    CHECK(!M_LoadList(CHARACTER_MARISA, 2));
    CHECK_EQ_INT(g_HighScores->first.names[0][0], 0xad);
    HighScores_Free();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(clears_below_extra_unlock_it_and_make_their_character_playable)
{
    for (size_t pass = 0; pass < 2; pass++) {
        SCORE_SOURCE original = {};
        SCORE_SOURCE user = {};
        VFS *const data = M_Files(&original, false);
        VFS *const native = M_Files(&user, true);
        M_BeginRecreated(data, native, PROGRAM_ENDING);
        if (pass == 0) {
            M_LoadList(CHARACTER_REIMU, 1);
            HighScores_MarkClear();
            M_Save();
        }
        M_LoadList(CHARACTER_MARISA, HIGH_SCORE_RANK_EXTRA);
        HighScores_MarkClear();
        M_Save();
        HighScores_EndProcess();
        HighScores_BeginProcess(PROGRAM_OPENING);
        M_ReadClearData();
        const HIGH_SCORES *const scores = g_HighScores;
        CHECK_EQ_INT(scores->cleared[CHARACTER_REIMU][1], pass == 0);
        CHECK(!scores->cleared[CHARACTER_REIMU][0]);
        CHECK(scores->cleared[CHARACTER_MARISA][HIGH_SCORE_RANK_EXTRA]);
        CHECK_EQ_INT(scores->extra_unlocked, pass == 0);
        CHECK_EQ_INT(scores->extra_playable[CHARACTER_REIMU], pass == 0);
        CHECK(!scores->extra_playable[CHARACTER_MARISA]);
        CHECK(!scores->extra_playable[CHARACTER_MIMA]);
        HighScores_Free();
        Vfs_Destroy(data);
        Vfs_Destroy(native);
    }
}

TEST(a_recreation_ends_only_its_characters_scan)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_BeginRecreated(data, native, PROGRAM_ENDING);
    M_LoadList(CHARACTER_MIMA, 0);
    HighScores_MarkClear();
    M_Save();
    M_LoadList(CHARACTER_YUUKA, 1);
    HighScores_MarkClear();
    M_Save();
    HighScores_Free();
    user.bytes[(2 * 5 + 2) * M_SECTION_SIZE + 2] ^= 1;
    const unsigned writes = user.writes;
    M_Begin(data, native, PROGRAM_OPENING);
    M_ReadClearData();
    CHECK_EQ_INT(user.writes, writes + 1);
    CHECK(g_HighScores->cleared[CHARACTER_MIMA][0]);
    CHECK(!g_HighScores->cleared[CHARACTER_YUUKA][1]);
    CHECK(g_HighScores->extra_unlocked);
    CHECK(g_HighScores->extra_playable[CHARACTER_MIMA]);
    CHECK(!g_HighScores->extra_playable[CHARACTER_YUUKA]);
    HighScores_Free();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(continue_entries_need_turbo_and_enter_the_list_main_holds)
{
    SCORE_SOURCE original = {};
    SCORE_SOURCE user = {};
    VFS *const data = M_Files(&original, false);
    VFS *const native = M_Files(&user, true);
    M_BeginRecreated(data, native, PROGRAM_MAIN);
    M_Flush();
    uint8_t high[HIGH_SCORE_DIGITS];
    HighScores_LoadTop(CHARACTER_REIMU, 1, high);
    CHECK_EQ_INT(high[6], 1);
    CHECK_EQ_INT(high[5], 0);
    HighScores_Edit()->first.names[0][0] = 0xad;
    const unsigned writes = user.writes;
    const uint8_t digits[HIGH_SCORE_DIGITS] = {
        0, 0, 0, 0, 0, 9, 0, 0,
    };
    HighScores_SaveContinue(CHARACTER_REIMU, 1, STAGE_EXTRA, false, digits);
    M_Flush();
    CHECK_EQ_INT(user.writes, writes);
    HighScores_SaveContinue(CHARACTER_REIMU, 1, STAGE_EXTRA, true, digits);
    M_Flush();
    CHECK_EQ_INT(user.writes, writes + 1);
    HighScores_EndProcess();
    HighScores_BeginProcess(PROGRAM_MAIN);
    M_LoadList(CHARACTER_REIMU, 1);
    const HIGH_SCORE_LIST *const list = &g_HighScores->first;
    CHECK_EQ_INT(list->names[0][0], 0xad);
    CHECK_EQ_INT(list->names[1][0], 0xac);
    CHECK_EQ_INT(list->names[1][7], 0xae);
    CHECK_EQ_INT(list->scores[1][5], 0xa9);
    CHECK_EQ_INT(list->stages[1], 0xa1);
    CHECK_EQ_INT(list->scores[2][5], 0xa8);
    HighScores_Free();
    Vfs_Destroy(data);
    Vfs_Destroy(native);
}

TEST(insertions_go_before_equal_scores_and_mark_their_stage)
{
    HIGH_SCORE_LIST list = {};
    Saves_ResetList(&list);
    const uint8_t equal[HIGH_SCORE_DIGITS] = {
        0, 0, 0, 0, 0, 8, 0, 0,
    };
    CHECK_EQ_INT(
        Saves_InsertHighScore(&list, equal, STAGE_THREE, END_SEQUENCE_SCORE),
        1);
    CHECK_EQ_INT(list.stages[1], 0xa3);
    CHECK_EQ_INT(list.names[1][0], 0xc4);
    CHECK_EQ_INT(list.scores[2][5], 0xa8);
    CHECK_EQ_INT(list.stages[2], 0xa5);
    CHECK_EQ_INT(list.names[4][8], 0);
    const uint8_t top[HIGH_SCORE_DIGITS] = {
        0, 0, 0, 0, 0, 0, 2, 0,
    };
    CHECK_EQ_INT(
        Saves_InsertHighScore(&list, top, STAGE_EXTRA, END_SEQUENCE_SCORE), 0);
    CHECK_EQ_INT(list.stages[0], 0xa1);
    CHECK_EQ_INT(
        Saves_InsertHighScore(&list, top, STAGE_SIX, END_SEQUENCE_GOOD), 0);
    CHECK_EQ_INT(list.stages[0], 0xe9);
    const HIGH_SCORE_LIST before = list;
    const uint8_t zero[HIGH_SCORE_DIGITS] = {};
    CHECK_EQ_INT(
        Saves_InsertHighScore(&list, zero, STAGE_ONE, END_SEQUENCE_SCORE),
        HIGH_SCORE_NO_ENTRY);
    CHECK(memcmp(&before, &list, sizeof(before)) == 0);
}

// Puts the entries below in the host before the cases run.
__attribute__((constructor)) static void M_UseHost(void)
{
    HOST *const host = FakeHost_Edit();
    host->get_files = M_GetFiles;
    host->get_user_files = M_GetUserFiles;
}
