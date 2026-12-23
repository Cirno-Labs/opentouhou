#include "tests/test.h"
#include "tests/test_dir.h"
#include "th10/replay.h"
#include "th10/saves.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_SUMMARY_SIZE 0x64
#define M_SUMMARY_SCORE 0x10
#define M_SUMMARY_STAGE_COUNT 0x4c

static SCORE_FILE m_File;
static SCORE_FILE m_Read;

static uint8_t *M_Write(const SCORE_FILE *const file, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(&writer, file);
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    return data;
}

static RESULT M_Read(const uint8_t *const data, const size_t size)
{
    Saves_ResetScoreFile(&m_Read);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const RESULT result = Saves_ReadScoreFile(&reader, &m_Read);
    Reader_Close(&reader);
    return result;
}

TEST(a_new_file_holds_the_default_high_scores_and_spell_cards)
{
    Saves_ResetScoreFile(&m_File);
    const SCORE_RECORD *const record = &m_File.records[SCORE_ALL_SHOTS];
    CHECK_EQ_INT(record->high_scores[DIFFICULTY_EXTRA][0].score, 1000000);
    CHECK_EQ_INT(record->high_scores[0][9].score, 100000);
    CHECK_EQ_INT(record->high_scores[0][9].stage, 1);
    CHECK_EQ_STR((const char *)record->high_scores[0][9].name, "--------");
    CHECK_EQ_INT(record->spell_cards[0].difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(record->spell_cards[109].index, 109);
    CHECK_EQ_INT(record->spell_cards[109].difficulty, DIFFICULTY_EXTRA);
    CHECK_EQ_STR((const char *)m_File.settings.last_name, "        ");
    CHECK_EQ_INT(m_File.flags, 0x100);
}

TEST(every_record_round_trips_through_the_file)
{
    Saves_ResetScoreFile(&m_File);
    m_File.flags = 0x123;
    SCORE_RECORD *const record = &m_File.records[4];
    record->high_scores[2][3].score = 4567;
    record->high_scores[2][3].slowdown = 1.5f;
    record->clears[DIFFICULTY_EXTRA] = 2;
    record->practice[DIFFICULTY_LUNATIC][5].open = true;
    record->practice[DIFFICULTY_LUNATIC][5].score = 89;
    record->spell_cards[7].captures = 3;
    record->spell_cards[7].attempts = 9;
    m_File.settings.bad_endings[0][1] = true;
    m_File.settings.cleared[1][2] = true;
    m_File.settings.any_cleared = true;
    m_File.settings.bgm_heard[17] = true;
    m_File.settings.random[511] = 0xbeef;

    size_t size = 0;
    uint8_t *const data = M_Write(&m_File, &size);
    CHECK_EQ_INT(data[0], 'T');
    CHECK(Result_Ignore(M_Read(data, size)));
    CHECK(memcmp(&m_Read, &m_File, sizeof(m_File)) == 0);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(a_file_without_the_magic_keeps_the_defaults)
{
    Saves_ResetScoreFile(&m_File);
    m_File.flags = 0x123;
    m_File.records[0].clears[0] = 1;
    size_t size = 0;
    uint8_t *const data = M_Write(&m_File, &size);
    data[0] = 'X';
    CHECK(!Result_Ignore(M_Read(data, size)));
    CHECK_EQ_INT(m_Read.flags, 0x100);
    CHECK_EQ_INT(m_Read.records[0].clears[0], 0);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(a_file_cut_short_fails)
{
    Saves_ResetScoreFile(&m_File);
    size_t size = 0;
    uint8_t *const data = M_Write(&m_File, &size);
    CHECK(!Result_Ignore(M_Read(data, size / 2)));
    CHECK(!Result_Ignore(M_Read(data, 10)));
    Allocator_Free(&g_HeapAllocator, data, size);
}

// Writes a replay of stage 1, without inputs, whose summary holds score.
static uint8_t *M_ReplayBytes(const int32_t score, size_t *const size)
{
    const size_t body_size = M_SUMMARY_SIZE + REPLAY_STAGE_RECORD_SIZE;
    uint8_t *const body = Mem_AllocZ(body_size);
    memcpy(body, "TEST    ", 8);
    const int32_t count = 1;
    memcpy(body + M_SUMMARY_SCORE, &score, sizeof(score));
    memcpy(body + M_SUMMARY_STAGE_COUNT, &count, sizeof(count));
    const int16_t stage = 1;
    memcpy(body + M_SUMMARY_SIZE, &stage, sizeof(stage));
    REPLAY_FILE file = {};
    file.body = body;
    file.body_size = body_size;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    Mem_Free(body);
    return data;
}

static void M_SetUp(const char *const user_dir)
{
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, user_dir)));
    Saves_Load();
}

static void M_TearDown(void)
{
    Saves_Free();
    ReplayFiles_Clear();
    NullHost_CloseFiles();
}

static bool M_FileEquals(
    const char *const path, const uint8_t *const data, const size_t size)
{
    READER reader;
    if (!Result_Log(Reader_OpenFile(&reader, path), LOG_LEVEL_ERROR)) {
        return false;
    }
    bool equal = Reader_Size(&reader) == size;
    for (size_t i = 0; equal && i < size; i++) {
        equal = Reader_ReadU8(&reader) == data[i];
    }
    Reader_Close(&reader);
    return equal;
}

TEST(slot_paths_name_the_numbered_replays)
{
    char *const first = Saves_GetSlotPath(0);
    char *const last = Saves_GetSlotPath(SAVED_REPLAY_SLOT_COUNT - 1);
    CHECK_EQ_STR(first, "replay/th10_01.rpy");
    CHECK_EQ_STR(last, "replay/th10_25.rpy");
    Mem_Free(first);
    Mem_Free(last);
}

TEST(a_put_replay_fills_its_slot_and_is_written_after_the_tick)
{
    char *const directory = TestDir_Prepare("put_replay");
    M_SetUp(directory);
    char *const path = Saves_GetSlotPath(4);
    char *const disk_path = TestDir_Join(directory, path);
    CHECK(!Saves_GetSlot(4)->valid);
    size_t size = 0;
    uint8_t *const data = M_ReplayBytes(333, &size);
    uint8_t *const copy = Mem_Dup(data, size);
    Saves_PutReplayFile(path, data, size);
    const SAVED_REPLAY *const slot = Saves_GetSlot(4);
    CHECK(slot->valid);
    CHECK_EQ_STR(slot->path, path);
    CHECK_EQ_INT(slot->summary.score, 333);
    size_t kept_size = 0;
    const uint8_t *const kept = ReplayFiles_Find(path, &kept_size);
    CHECK(kept != nullptr && kept_size == size);
    CHECK(!File_Exists(disk_path));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(M_FileEquals(disk_path, copy, size));
    M_TearDown();
    Mem_Free(copy);
    Mem_Free(disk_path);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(a_put_replay_replaces_the_one_read_from_its_slot)
{
    char *const directory = TestDir_Prepare("replace_replay");
    char *const replay_dir = TestDir_Join(directory, "replay");
    char *const disk_path = TestDir_Join(replay_dir, "th10_03.rpy");
    CHECK(Result_Log(File_MakeDir(replay_dir), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const first = M_ReplayBytes(111, &size);
    TestDir_Write(disk_path, first, size);
    Allocator_Free(&g_HeapAllocator, first, size);
    M_SetUp(directory);
    CHECK_EQ_INT(Saves_GetSlot(2)->summary.score, 111);
    uint8_t *const data = M_ReplayBytes(222, &size);
    uint8_t *const copy = Mem_Dup(data, size);
    Saves_PutReplayFile("replay/th10_03.rpy", data, size);
    CHECK_EQ_INT(Saves_GetSlot(2)->summary.score, 222);
    CHECK(!M_FileEquals(disk_path, copy, size));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(M_FileEquals(disk_path, copy, size));
    M_TearDown();
    Mem_Free(copy);
    Mem_Free(disk_path);
    Mem_Free(replay_dir);
    Mem_Free(directory);
}

TEST(a_tick_writes_both_the_score_file_and_a_replay)
{
    char *const directory = TestDir_Prepare("score_and_replay");
    char *const score_path = TestDir_Join(directory, "scoreth10.dat");
    char *const replay_path = TestDir_Join(directory, "replay/th10_25.rpy");
    M_SetUp(directory);
    SCORE_FILE *const file = &m_File;
    Saves_LoadScoreRecords(file->records, &file->settings);
    Saves_PutScoreRecords(file->records, &file->settings);
    size_t size = 0;
    uint8_t *const data = M_ReplayBytes(444, &size);
    Saves_PutReplayFile("replay/th10_25.rpy", data, size);
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(File_Exists(score_path));
    CHECK(File_Exists(replay_path));
    M_TearDown();
    Mem_Free(replay_path);
    Mem_Free(score_path);
    Mem_Free(directory);
}
