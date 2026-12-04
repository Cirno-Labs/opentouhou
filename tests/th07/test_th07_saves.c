#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th07/replay_lzss_literals.h"
#include "th07/game_manager.h"
#include "th07/replay.h"
#include "th07/saves.h"
#include "th07/session.h"

#include "core/base/memory.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "shell/null.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

static uint8_t *M_TakeBuffer(WRITER *const writer, size_t *const size)
{
    uint8_t *const data = Writer_TakeBuffer(writer, size);
    Result_Ignore(Writer_Close(writer));
    return data;
}

// Returns a score file whose list of shot 2 on Hard holds score, and whose
// clears of shot 1 show stage 4.
static uint8_t *M_ScoreBytes(const uint32_t score, size_t *const size)
{
    static SPELL_CARD_RECORD cards[SPELL_CARD_COUNT];
    static CLEAR_RECORD clears[SCORE_SHOT_COUNT];
    static PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                                   [SCORE_PRACTICE_DIFFICULTY_COUNT];
    static SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
    static const LAST_NAME_RECORD last_name = {
        .header = { .magic = 0x4d4e534c, .size = 0x18, .size2 = 0x18 },
    };
    static PLAY_STATS_RECORD play_stats;
    const SCORE_FILE empty = {};
    Saves_LoadClears(&empty, clears);
    Saves_LoadPractice(&empty, practice);
    memset(cards, 0, sizeof(cards));
    clears[1].with_continues[2] = 4;
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        for (int32_t s = 0; s < SCORE_SHOT_COUNT; s++) {
            Saves_InitScoreList(&lists[d][s], d);
        }
    }
    const HIGH_SCORE entry = {
        .magic = HIGH_SCORE_MAGIC,
        .score = score,
        .continues_used = 3,
    };
    Saves_InsertScore(&lists[2][2], &entry);
    play_stats.header.magic = 0x54534c50;
    play_stats.header.size = 0x160;
    play_stats.header.version = 1;
    play_stats.play_hours = 11;
    const SCORE_RECORDS records = {
        cards, clears, practice, &last_name, &play_stats,
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(&writer, &empty, lists, &records, 0x21, 0x43);
    return M_TakeBuffer(&writer, size);
}

static uint8_t *M_ReplayBytes(const uint32_t score, size_t *const size)
{
    REPLAY_FRAME frames[] = { { 0, 0 }, { 5, 0 }, { 0, 0 } };
    REPLAY_STAGE stage = { .lives = 2, .frames = frames, .frame_count = 3 };
    uint8_t fps[] = { 60, 60 };
    const REPLAY_FILE file = {
        .shot = 3,
        .difficulty = 1,
        .date = "11/16",
        .name = "TEST",
        .score = score,
        .stages = { [1] = &stage },
        .fps = { [1] = fps },
        .fps_counts = { [1] = 2 },
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const uint8_t random[3] = { 70, 1, 2 };
    CHECK(Result_Log(Replay_Write(&file, &writer, random), LOG_LEVEL_ERROR));
    return M_TakeBuffer(&writer, size);
}

static void M_Save(
    const char *const path, uint8_t *const data, const size_t size)
{
    TestDir_Write(path, data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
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

static void M_SetUp(const char *const user_dir)
{
    GameManager_Reset(&g_GameManager);
    Session_Reset();
    Session_SetShotIndex(2);
    Session_SetDifficulty(2);
    Random_SetSeed(0x1234);
    CHECK(Result_Ignore(NullShell_OpenFiles(nullptr, user_dir)));
    Saves_Load();
    Saves_LoadPlayStats();
}

static void M_TearDown(void)
{
    Saves_Free();
    ReplayFiles_Clear();
    NullShell_CloseFiles();
}

// Opens a user directory whose score.dat holds a high score of score.
static char *M_OpenWithScore(const char *const name, const uint32_t score)
{
    char *const directory = TestDir_Prepare(name);
    char *const path = TestDir_Join(directory, "score.dat");
    size_t size;
    uint8_t *const data = M_ScoreBytes(score, &size);
    M_Save(path, data, size);
    Mem_Free(path);
    M_SetUp(directory);
    return directory;
}

static SPELL_CARD_RECORD *M_Card(const int32_t index)
{
    return &g_GameManager.records.spell_cards[index];
}

TEST(open_reads_the_game_records_of_the_score_file)
{
    char *const directory = M_OpenWithScore("open", 4000000);
    Saves_LoadGameRecords();
    CHECK_EQ_INT(g_Session->score.high, 4000000);
    CHECK_EQ_INT(g_Session->score.high_continues, 3);
    CHECK_EQ_INT(g_GameManager.records.clears[1].with_continues[2], 4);
    CHECK_EQ_INT(g_GameManager.records.play_stats.play_hours, 11);
    M_TearDown();
    Mem_Free(directory);
}

TEST(open_treats_an_invalid_score_file_as_empty)
{
    char *const directory = TestDir_Prepare("invalid");
    char *const path = TestDir_Join(directory, "score.dat");
    TestDir_Write(path, "not a score file at all, too short?", 36);
    M_SetUp(directory);
    Saves_LoadGameRecords();
    CHECK_EQ_INT(g_Session->score.high, SCORE_DEFAULT_HIGH_SCORE);
    CHECK_EQ_INT(g_GameManager.records.play_stats.header.size, 0x160);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(save_score_draws_the_key_and_random_byte)
{
    M_SetUp(nullptr);
    RANDOM expected = *g_Random;
    const uint8_t key = (uint8_t)RandomReference_U16InRange(&expected, 256);
    const uint8_t random = (uint8_t)RandomReference_U16InRange(&expected, 256);
    Saves_SaveScore();
    CHECK(memcmp(g_Random, &expected, sizeof(expected)) == 0);
    const SCORE_FILE *const file = Saves_GetScoreFile();
    CHECK_EQ_INT(file->data[1], key);
    CHECK_EQ_INT(file->data[6], random);
    M_TearDown();
}

TEST(save_score_reloads_the_records_and_keeps_the_play_stats)
{
    char *const directory = M_OpenWithScore("reload", 4000000);
    g_GameManager.records.clears[1].with_continues[2] = 6;
    g_GameManager.records.practice[0][0][0].score = 99;
    g_GameManager.records.play_stats.play_hours = 12;
    Saves_SaveScore();
    CHECK_EQ_INT(g_GameManager.records.clears[1].with_continues[2], 4);
    CHECK_EQ_INT(g_GameManager.records.practice[0][0][0].score, 0);
    uint8_t high_continues = 0;
    CHECK_EQ_INT(
        Saves_GetHighScore(Saves_GetScoreFile(), 2, 2, &high_continues),
        4000000);
    g_GameManager.records.play_stats.play_hours = 0;
    Saves_LoadPlayStats();
    CHECK_EQ_INT(g_GameManager.records.play_stats.play_hours, 12);
    M_TearDown();
    Mem_Free(directory);
}

TEST(a_saved_score_file_is_written_after_the_tick)
{
    char *const directory = TestDir_Prepare("write");
    char *const path = TestDir_Join(directory, "score.dat");
    M_SetUp(directory);
    g_GameManager.records.play_stats.play_hours = 3;
    Saves_SaveScore();
    CHECK(!File_Exists(path));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(File_Exists(path));
    M_TearDown();
    M_SetUp(directory);
    CHECK_EQ_INT(g_GameManager.records.play_stats.play_hours, 3);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(saves_without_a_user_directory_stay_in_memory_and_fail_to_write)
{
    M_SetUp(nullptr);
    g_GameManager.records.play_stats.play_hours = 5;
    Saves_SaveScore();
    const RESULT result = Saves_Write();
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    g_GameManager.records.play_stats.play_hours = 0;
    Saves_LoadPlayStats();
    CHECK_EQ_INT(g_GameManager.records.play_stats.play_hours, 5);
    M_TearDown();
}

TEST(put_replay_file_replaces_a_listed_replay_and_writes_it)
{
    char *const directory = TestDir_Prepare("resave");
    char *const replay_dir = TestDir_Join(directory, "replay");
    char *const replay_path = TestDir_Join(replay_dir, "th7_03.rpy");
    CHECK(Result_Log(File_MakeDir(replay_dir), LOG_LEVEL_ERROR));
    size_t size;
    uint8_t *const first = M_ReplayBytes(111, &size);
    M_Save(replay_path, first, size);
    M_SetUp(directory);
    SAVED_REPLAY listed[SAVED_REPLAY_COUNT];
    CHECK_EQ_INT(Saves_ListReplays(listed), 1);
    char path[SAVED_REPLAY_PATH_SIZE];
    memcpy(path, listed[0].path, sizeof(path));

    uint8_t *const data = M_ReplayBytes(222, &size);
    uint8_t *const copy = Mem_Dup(data, size);
    Saves_PutReplayFile(path, data, size);
    CHECK_EQ_INT(Saves_ListReplays(listed), 1);
    CHECK_EQ_INT(listed[0].summary.score, 222);
    CHECK_EQ_STR(listed[0].label, "No.03");
    size_t kept_size;
    const uint8_t *const kept = ReplayFiles_Find(path, &kept_size);
    CHECK(kept != nullptr && kept_size == size);
    CHECK(memcmp(kept, copy, size) == 0);
    CHECK(!M_FileEquals(replay_path, copy, size));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(M_FileEquals(replay_path, copy, size));
    M_TearDown();
    Mem_Free(copy);
    Mem_Free(replay_path);
    Mem_Free(replay_dir);
    Mem_Free(directory);
}

TEST(put_replay_file_keeps_a_path_outside_the_replay_directory_in_memory)
{
    char *const directory = TestDir_Prepare("outside");
    char *const user_dir = TestDir_Join(directory, "user");
    CHECK(Result_Log(File_MakeDir(user_dir), LOG_LEVEL_ERROR));
    M_SetUp(user_dir);
    const char *const paths[] = { "th7_01.rpy", "scratch/th7_01.rpy" };
    for (int32_t i = 0; i < 2; i++) {
        size_t size;
        uint8_t *const data = M_ReplayBytes(5, &size);
        Saves_PutReplayFile(paths[i], data, size);
        size_t kept_size;
        CHECK(ReplayFiles_Find(paths[i], &kept_size) != nullptr);
    }
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    FILE_LIST list;
    CHECK(Result_Log(
        File_ListDir(user_dir, &g_HeapAllocator, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 0);
    File_FreeList(&list);
    M_TearDown();
    Mem_Free(user_dir);
    Mem_Free(directory);
}

TEST(put_replay_file_fills_an_empty_slot)
{
    char *const directory = TestDir_Prepare("new_slot");
    M_SetUp(directory);
    char *const path = Saves_GetSlotPath(4);
    CHECK(!Saves_GetSlot(4)->valid);
    size_t size;
    uint8_t *const data = M_ReplayBytes(333, &size);
    Saves_PutReplayFile(path, data, size);
    const SAVED_REPLAY *const slot = Saves_GetSlot(4);
    CHECK(slot->valid);
    CHECK_EQ_STR(slot->path, path);
    CHECK_EQ_STR(slot->label, "No.05");
    CHECK_EQ_INT(slot->summary.score, 333);
    size_t kept_size;
    CHECK(ReplayFiles_Find(path, &kept_size) != nullptr);
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    char *const disk_path = TestDir_Join(directory, path);
    CHECK(File_Exists(disk_path));
    Mem_Free(disk_path);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(the_clock_counts_frames_only_while_playing)
{
    M_SetUp(nullptr);
    Saves_ResetFrames();
    Saves_SetDate("12/24");
    Saves_CountFrames(60.0f);
    g_GameManager.mode.playing = true;
    const float rates[] = { 60.0f, 50.0f, 40.0f, 20.0f };
    for (int32_t i = 0; i < 4; i++) {
        Saves_CountFrames(rates[i]);
    }
    const SAVES_CLOCK *const clock = Saves_GetClock();
    CHECK_EQ_STR(clock->date, "12/24");
    CHECK(clock->expected_frames == 240.0f);
    CHECK(clock->achieved_frames == 60.0f + 48.0f + 36.0f + 30.0f);
    Saves_ResetFrames();
    CHECK(clock->expected_frames == 0.0f);
    CHECK(clock->achieved_frames == 0.0f);
    M_TearDown();
}

TEST(attempt_stores_the_name_and_counts_for_the_shot_and_every_shot)
{
    M_SetUp(nullptr);
    Saves_LoadGameRecords();
    SPELL_CARD_RECORD *const card = M_Card(7);
    memset(card->name, 0xcc, sizeof(card->name));
    Saves_AddSpellCardAttempt(7, "AB");
    CHECK_EQ_STR((const char *)card->name, "AB");
    CHECK_EQ_INT(card->name[3], 0xcc);
    CHECK_EQ_INT(card->attempts[2], 1);
    CHECK_EQ_INT(card->attempts[SCORE_ALL_SHOTS], 1);
    CHECK_EQ_INT(card->checksum, (uint8_t)('A' + 'B' + 2));
    Saves_AddSpellCardAttempt(7, "AB");
    CHECK_EQ_INT(card->attempts[2], 2);
    int32_t captures;
    int32_t attempts;
    Saves_GetSpellCardRecord(7, &captures, &attempts);
    CHECK_EQ_INT(captures, 0);
    CHECK_EQ_INT(attempts, 2);
    M_TearDown();
}

TEST(attempt_resets_the_counts_when_the_checksum_does_not_match)
{
    M_SetUp(nullptr);
    Saves_LoadGameRecords();
    SPELL_CARD_RECORD *const card = M_Card(3);
    card->attempts[0] = 40;
    card->captures[6] = 20;
    card->max_bonus[1] = 1000;
    card->checksum = 0;
    Saves_AddSpellCardAttempt(3, "X");
    CHECK_EQ_INT(card->attempts[0], 0);
    CHECK_EQ_INT(card->captures[6], 0);
    CHECK_EQ_INT(card->max_bonus[1], 0);
    CHECK_EQ_INT(card->attempts[6], 1);
    M_TearDown();
}

TEST(counts_stop_at_9999)
{
    M_SetUp(nullptr);
    Saves_LoadGameRecords();
    SPELL_CARD_RECORD *const card = M_Card(0);
    Saves_AddSpellCardAttempt(0, "A");
    card->attempts[2] = 9999;
    card->captures[6] = 9999;
    card->checksum = (uint8_t)(card->checksum + 9998 + 9999);
    Saves_AddSpellCardAttempt(0, "A");
    Saves_AddSpellCardCapture(0, 10);
    CHECK_EQ_INT(card->attempts[2], 9999);
    CHECK_EQ_INT(card->attempts[6], 2);
    CHECK_EQ_INT(card->captures[6], 9999);
    CHECK_EQ_INT(card->captures[2], 1);
    M_TearDown();
}

TEST(capture_keeps_the_best_bonus_compared_unsigned)
{
    M_SetUp(nullptr);
    Saves_LoadGameRecords();
    SPELL_CARD_RECORD *const card = M_Card(9);
    Saves_AddSpellCardCapture(9, 500);
    Saves_AddSpellCardCapture(9, 300);
    CHECK_EQ_INT(card->max_bonus[2], 500);
    CHECK_EQ_INT(card->max_bonus[SCORE_ALL_SHOTS], 500);
    Saves_AddSpellCardCapture(9, -1);
    CHECK_EQ_INT(card->max_bonus[2], 0xffffffff);
    CHECK_EQ_INT(card->captures[2], 3);
    M_TearDown();
}

TEST(load_game_records_empties_the_spell_cards)
{
    M_SetUp(nullptr);
    M_Card(5)->captures[6] = 7;
    Saves_LoadGameRecords();
    CHECK_EQ_INT(M_Card(5)->captures[6], 0);
    CHECK_EQ_INT(M_Card(5)->header.magic, SPELL_CARD_MAGIC);
    CHECK_EQ_INT(M_Card(5)->header.size, 0x78);
    CHECK_EQ_INT(M_Card(5)->index, 5);
    M_TearDown();
}

TEST(load_game_records_keeps_a_copy_of_the_spell_cards)
{
    M_SetUp(nullptr);
    Saves_LoadGameRecords();
    const GAME_MANAGER *const gm = &g_GameManager;
    CHECK(
        memcmp(
            gm->records.saved_spell_cards, gm->records.spell_cards,
            sizeof(gm->records.spell_cards))
        == 0);
    M_TearDown();
}

TEST(load_title_records_keeps_the_spell_cards)
{
    M_SetUp(nullptr);
    M_Card(5)->captures[6] = 7;
    g_GameManager.records.clears[0].no_continues[0] = 9;
    Saves_LoadTitleRecords();
    CHECK_EQ_INT(M_Card(5)->captures[6], 7);
    CHECK_EQ_INT(g_GameManager.records.clears[0].no_continues[0], 1);
    M_TearDown();
}

#define M_HEADER_SIZE 0x1c

typedef struct {
    uint8_t data[0x4000];
    int32_t size;
} M_BYTES;

static SPELL_CARD_RECORD m_Cards[SPELL_CARD_COUNT];
static CLEAR_RECORD m_Clears[SCORE_SHOT_COUNT];
static PRACTICE_RECORD m_Practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                                 [SCORE_PRACTICE_DIFFICULTY_COUNT];
static SCORE_LIST m_Lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
static LAST_NAME_RECORD m_LastName;
static PLAY_STATS_RECORD m_PlayStats;

static void M_Put8(M_BYTES *const bytes, const uint32_t value)
{
    bytes->data[bytes->size++] = (uint8_t)value;
}

static void M_Put16(M_BYTES *const bytes, const uint32_t value)
{
    M_Put8(bytes, value);
    M_Put8(bytes, value >> 8);
}

static void M_Put32(M_BYTES *const bytes, const uint32_t value)
{
    M_Put16(bytes, value);
    M_Put16(bytes, value >> 16);
}

static void M_PutN(M_BYTES *const bytes, const int32_t count, const uint8_t v)
{
    for (int32_t i = 0; i < count; i++) {
        M_Put8(bytes, v);
    }
}

static uint32_t M_Get16(const uint8_t *const data, const int32_t at)
{
    return (uint32_t)data[at] | (uint32_t)data[at + 1] << 8;
}

static uint32_t M_Get32(const uint8_t *const data, const int32_t at)
{
    return M_Get16(data, at) | M_Get16(data, at + 2) << 16;
}

static void M_PutChunkHeader(
    M_BYTES *const bytes, const char *const magic, const uint32_t size,
    const uint32_t version)
{
    for (int32_t i = 0; i < 4; i++) {
        M_Put8(bytes, (uint8_t)magic[i]);
    }
    M_Put16(bytes, size);
    M_Put16(bytes, size);
    M_Put8(bytes, version);
    M_PutN(bytes, 3, 0);
}

static void M_Start(M_BYTES *const bytes)
{
    memset(bytes, 0, sizeof(*bytes));
    M_PutChunkHeader(bytes, "TH7K", 12, 1);
}

static void M_PutHighScore(
    M_BYTES *const bytes, const uint32_t score, const int32_t shot,
    const int32_t difficulty, const uint32_t version)
{
    M_PutChunkHeader(bytes, "HSCR", 0x28, version);
    M_Put32(bytes, score);
    M_Put32(bytes, 0x3f800000); // 1.0f
    M_Put8(bytes, (uint32_t)shot);
    M_Put8(bytes, (uint32_t)difficulty);
    M_Put8(bytes, 3);
    for (int32_t i = 0; i < 9; i++) {
        M_Put8(bytes, (uint8_t)"ABCDEFGH"[i]);
    }
    for (int32_t i = 0; i < 6; i++) {
        M_Put8(bytes, (uint8_t)"11/16"[i]);
    }
    M_Put8(bytes, 2);
    M_Put8(bytes, 0);
}

static void M_PutSpellCard(M_BYTES *const bytes, const int32_t index)
{
    M_PutChunkHeader(bytes, "CATK", 0x78, 1);
    for (int32_t i = 0; i < 7; i++) {
        M_Put32(bytes, (uint32_t)(1000 * i));
    }
    M_Put16(bytes, (uint32_t)index);
    M_Put8(bytes, 0x42);
    M_Put8(bytes, 'C');
    M_Put8(bytes, 0);
    M_PutN(bytes, 0x31 - 2, 0xcc);
    for (int32_t i = 0; i < 14; i++) {
        M_Put16(bytes, (uint32_t)i);
    }
}

static void M_PutClear(M_BYTES *const bytes, const int32_t shot)
{
    M_PutChunkHeader(bytes, "CLRD", 0x1c, 1);
    for (int32_t i = 0; i < 12; i++) {
        M_Put8(bytes, (uint32_t)(10 + i));
    }
    M_Put8(bytes, (uint32_t)shot);
    M_PutN(bytes, 3, 0);
}

static void M_PutPractice(
    M_BYTES *const bytes, const uint32_t score, const int32_t shot,
    const int32_t stage, const int32_t difficulty)
{
    M_PutChunkHeader(bytes, "PSCR", 0x18, 1);
    M_Put32(bytes, 5);
    M_Put32(bytes, score);
    M_Put8(bytes, (uint32_t)shot);
    M_Put8(bytes, (uint32_t)difficulty);
    M_Put8(bytes, (uint32_t)stage);
    M_Put8(bytes, 0);
}

static void M_PutPlayStats(M_BYTES *const bytes, const uint32_t hours)
{
    M_PutChunkHeader(bytes, "PLST", 0x160, 1);
    M_PutN(bytes, 16, 0);
    M_Put32(bytes, hours);
    M_PutN(bytes, 0x160 - 12 - 20, 0);
}

// Encrypts size bytes of data as SaveScoreDat does.
static void M_Encrypt(uint8_t *const data, const int32_t size)
{
    uint8_t *p = data + 1;
    uint8_t rolling = *p;
    for (int32_t m = size - 2; m > 0; m--, p++) {
        const uint8_t previous = p[1];
        rolling = (uint8_t)(((rolling & 0xe0) >> 5) | ((rolling & 0x1f) << 3));
        p[1] ^= rolling;
        rolling = (uint8_t)(rolling + previous);
    }
}

// Packs chunks as LZSS literals behind a header, as SaveScoreDat lays the
// file out, and encrypts it with key as SaveScoreDat does.
static void M_Seal(
    const M_BYTES *const chunks, const uint8_t key, M_BYTES *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *const data = out->data;
    const size_t packed = ReplayTestLzss_EncodeLiterals(
        chunks->data, (size_t)chunks->size, data + M_HEADER_SIZE);
    out->size = M_HEADER_SIZE + (int32_t)packed;
    data[1] = key;
    data[4] = 0xb;
    data[8] = M_HEADER_SIZE;
    const uint32_t fields[] = {
        (uint32_t)(M_HEADER_SIZE + chunks->size),
        (uint32_t)chunks->size,
        (uint32_t)packed,
    };
    for (int32_t i = 0; i < 3; i++) {
        for (int32_t b = 0; b < 4; b++) {
            data[0x10 + 4 * i + b] = (uint8_t)(fields[i] >> (8 * b));
        }
    }
    uint16_t checksum = 0;
    for (int32_t i = 4; i < out->size; i++) {
        checksum = (uint16_t)(checksum + data[i]);
    }
    data[2] = (uint8_t)checksum;
    data[3] = (uint8_t)(checksum >> 8);
    M_Encrypt(data, out->size);
}

static SCORE_FILE M_ReadBytes(const uint8_t *const data, const size_t size)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    SCORE_FILE file;
    CHECK(Result_Log(Saves_ReadScoreFile(&reader, &file), LOG_LEVEL_ERROR));
    return file;
}

static SCORE_FILE M_Read(const M_BYTES *const chunks)
{
    M_BYTES sealed;
    M_Seal(chunks, 0x5a, &sealed);
    return M_ReadBytes(sealed.data, (size_t)sealed.size);
}

static bool M_ReadFails(const M_BYTES *const bytes)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes->data, (size_t)bytes->size, nullptr);
    SCORE_FILE file;
    const RESULT result = Saves_ReadScoreFile(&reader, &file);
    const bool failed = !IS_OK(result);
    Result_Ignore(result);
    CHECK(file.data == nullptr);
    Saves_FreeScoreFile(&file);
    return failed;
}

static bool M_ChunksFail(const M_BYTES *const chunks)
{
    M_BYTES sealed;
    M_Seal(chunks, 0x5a, &sealed);
    return M_ReadFails(&sealed);
}

static void M_ResetRecords(void)
{
    memset(m_Cards, 0, sizeof(m_Cards));
    const SCORE_FILE empty = {};
    Saves_LoadClears(&empty, m_Clears);
    Saves_LoadPractice(&empty, m_Practice);
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        for (int32_t s = 0; s < SCORE_SHOT_COUNT; s++) {
            Saves_InitScoreList(&m_Lists[d][s], d);
        }
    }
    memset(&m_LastName, 0, sizeof(m_LastName));
    m_LastName.header = (SCORE_RECORD_HEADER) {
        .magic = 0x4d4e534c,
        .size = 0x18,
        .size2 = 0x18,
        .version = 1,
    };
    memcpy(m_LastName.name, "        ", 9);
    memset(&m_PlayStats, 0, sizeof(m_PlayStats));
    m_PlayStats.header = (SCORE_RECORD_HEADER) {
        .magic = 0x54534c50,
        .size = 0x160,
        .size2 = 0x160,
        .version = 1,
    };
}

static uint8_t *M_Write(
    const SCORE_FILE *const previous, const uint8_t key, const uint8_t random,
    size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const SCORE_RECORDS records = {
        .spell_cards = m_Cards,
        .clears = m_Clears,
        .practice = m_Practice,
        .last_name = &m_LastName,
        .play_stats = &m_PlayStats,
    };
    Saves_WriteScoreFile(&writer, previous, m_Lists, &records, key, random);
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return data;
}

// Writes the records and reads the file back.
static SCORE_FILE M_WriteAndRead(void)
{
    const SCORE_FILE previous = {};
    size_t size;
    uint8_t *const data = M_Write(&previous, 0x12, 0x34, &size);
    const SCORE_FILE file = M_ReadBytes(data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    return file;
}

TEST(read_unpacks_a_hand_built_file)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutHighScore(&chunks, 5000000, 1, 2, 1);
    SCORE_FILE file = M_Read(&chunks);
    CHECK_EQ_INT(file.size, M_HEADER_SIZE + chunks.size);
    CHECK(memcmp(file.data + M_HEADER_SIZE, chunks.data, chunks.size) == 0);
    SCORE_LIST list = {};
    Saves_LoadHighScores(&file, &list, 1, 2);
    CHECK_EQ_INT(list.count, 1);
    const HIGH_SCORE *const entry = &list.entries[0];
    CHECK_EQ_INT(entry->score, 5000000);
    CHECK(entry->slowdown == 1.0f);
    CHECK_EQ_INT(entry->stage, 3);
    CHECK_EQ_STR((const char *)entry->name, "ABCDEFGH");
    CHECK_EQ_STR(entry->date, "11/16");
    CHECK_EQ_INT(entry->continues_used, 2);
    Saves_FreeScoreFile(&file);
}

TEST(read_rejects_a_short_file)
{
    M_BYTES bytes = { .size = M_HEADER_SIZE - 1 };
    CHECK(M_ReadFails(&bytes));
}

TEST(read_rejects_a_wrong_checksum)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_BYTES sealed;
    M_Seal(&chunks, 0x5a, &sealed);
    sealed.data[sealed.size - 1] ^= 1;
    CHECK(M_ReadFails(&sealed));
}

TEST(read_rejects_a_file_without_a_version_1_th7k)
{
    M_BYTES chunks = {};
    M_PutClear(&chunks, 0);
    CHECK(M_ChunksFail(&chunks));
    M_Start(&chunks);
    M_PutChunkHeader(&chunks, "TH7K", 12, 2);
    CHECK(M_ChunksFail(&chunks));
}

TEST(read_rejects_a_zero_size_chunk)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutChunkHeader(&chunks, "XXXX", 0, 1);
    CHECK(M_ChunksFail(&chunks));
}

TEST(read_rejects_a_chunk_header_past_the_data)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutChunkHeader(&chunks, "XXXX", 6, 1);
    CHECK(M_ChunksFail(&chunks));
}

TEST(read_keeps_the_game_version_without_a_check)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutChunkHeader(&chunks, "VRSM", 0x1c, 1);
    M_PutN(&chunks, 0x10, 0xee);
    SCORE_FILE file = M_Read(&chunks);
    Saves_FreeScoreFile(&file);
}

TEST(load_skips_other_versions)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutHighScore(&chunks, 7000000, 0, 0, 2);
    SCORE_FILE file = M_Read(&chunks);
    uint8_t continues = 9;
    CHECK_EQ_INT(Saves_GetHighScore(&file, 0, 0, &continues), 100000);
    CHECK_EQ_INT(continues, 0);
    Saves_FreeScoreFile(&file);
}

TEST(defaults_count_down_from_100000)
{
    SCORE_LIST list;
    Saves_InitScoreList(&list, 3);
    CHECK_EQ_INT(list.count, 10);
    CHECK_EQ_INT(list.entries[0].score, 100000);
    CHECK_EQ_INT(list.entries[9].score, 10000);
    CHECK_EQ_INT(list.entries[9].difficulty, 3);
    CHECK_EQ_INT(list.entries[9].magic, HIGH_SCORE_DEFAULT_MAGIC);
    CHECK_EQ_STR((const char *)list.entries[0].name, "--------");
    CHECK_EQ_STR(list.entries[0].date, "--/--");
}

TEST(insert_places_a_tie_first)
{
    SCORE_LIST list;
    Saves_InitScoreList(&list, 0);
    const HIGH_SCORE entry = { .magic = HIGH_SCORE_MAGIC, .score = 50000 };
    CHECK_EQ_INT(Saves_InsertScore(&list, &entry), 5);
    CHECK_EQ_INT(list.entries[5].magic, HIGH_SCORE_MAGIC);
    CHECK_EQ_INT(list.entries[6].score, 50000);
    CHECK_EQ_INT(list.entries[9].score, 20000);
}

TEST(high_score_has_a_floor_of_100000_and_takes_the_best_continues)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutHighScore(&chunks, 90000, 4, 1, 1);
    SCORE_FILE file = M_Read(&chunks);
    uint8_t continues;
    CHECK_EQ_INT(Saves_GetHighScore(&file, 4, 1, &continues), 100000);
    CHECK_EQ_INT(continues, 2);
    Saves_FreeScoreFile(&file);
}

TEST(spell_cards_stop_at_an_index_out_of_range)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutSpellCard(&chunks, 0x8c);
    M_PutSpellCard(&chunks, 0x8d);
    M_PutSpellCard(&chunks, 3);
    SCORE_FILE file = M_Read(&chunks);
    memset(m_Cards, 0, sizeof(m_Cards));
    m_Cards[3].attempts[0] = 77;
    Saves_LoadSpellCards(&file, m_Cards);
    const SPELL_CARD_RECORD *const card = &m_Cards[0x8c];
    CHECK_EQ_INT(card->header.magic, SPELL_CARD_MAGIC);
    CHECK_EQ_INT(card->max_bonus[6], 6000);
    CHECK_EQ_INT(card->checksum, 0x42);
    CHECK_EQ_INT(card->name[0], 'C');
    CHECK_EQ_INT(card->name[2], 0xcc);
    CHECK_EQ_INT(card->attempts[6], 6);
    CHECK_EQ_INT(card->captures[6], 13);
    CHECK_EQ_INT(m_Cards[3].attempts[0], 77);
    Saves_FreeScoreFile(&file);
}

TEST(clears_default_to_stage_one_and_stop_at_a_bad_shot)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutClear(&chunks, 5);
    M_PutClear(&chunks, 6);
    M_PutClear(&chunks, 0);
    SCORE_FILE file = M_Read(&chunks);
    Saves_LoadClears(&file, m_Clears);
    CHECK_EQ_INT(m_Clears[5].no_continues[0], 10);
    CHECK_EQ_INT(m_Clears[5].with_continues[5], 21);
    CHECK_EQ_INT(m_Clears[0].no_continues[0], 1);
    CHECK_EQ_INT(m_Clears[0].no_continues[5], 0);
    CHECK_EQ_INT(m_Clears[0].header.magic, 0x44524c43);
    CHECK_EQ_INT(m_Clears[0].header.size, 0x1c);
    Saves_FreeScoreFile(&file);
}

TEST(practice_admits_difficulty_four_into_the_next_stage)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutPractice(&chunks, 111, 1, 2, 4);
    M_PutPractice(&chunks, 222, 5, 6, 0);
    M_PutPractice(&chunks, 333, 0, 0, 5);
    M_PutPractice(&chunks, 444, 0, 0, 0);
    SCORE_FILE file = M_Read(&chunks);
    Saves_LoadPractice(&file, m_Practice);
    CHECK_EQ_INT(m_Practice[1][3][0].score, 111);
    CHECK_EQ_INT(m_Practice[1][3][0].stage, 2);
    CHECK_EQ_INT(m_Practice[1][3][0].play_count, 5);
    CHECK_EQ_INT(m_Practice[0][0][0].score, 0);
    CHECK_EQ_INT(m_Practice[2][1][3].stage, 1);
    Saves_FreeScoreFile(&file);
}

TEST(play_stats_take_the_last_record_and_last_name_the_first)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutPlayStats(&chunks, 3);
    M_PutChunkHeader(&chunks, "LSNM", 0x18, 1);
    M_PutN(&chunks, 12, 'A');
    M_PutChunkHeader(&chunks, "LSNM", 0x18, 1);
    M_PutN(&chunks, 12, 'B');
    M_PutPlayStats(&chunks, 8);
    SCORE_FILE file = M_Read(&chunks);
    PLAY_STATS_RECORD stats = {};
    Saves_CopyPlayStats(&file, &stats);
    CHECK_EQ_INT(stats.play_hours, 8);
    LAST_NAME_RECORD name = {};
    CHECK(Saves_CopyLastName(&file, &name));
    CHECK_EQ_INT(name.name[11], 'A');
    Saves_FreeScoreFile(&file);
    const SCORE_FILE empty = {};
    stats.play_hours = 9;
    Saves_CopyPlayStats(&empty, &stats);
    CHECK_EQ_INT(stats.play_hours, 9);
    CHECK(!Saves_CopyLastName(&empty, &name));
}

TEST(load_stops_at_a_record_past_the_data)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutClear(&chunks, 1);
    M_PutChunkHeader(&chunks, "CLRD", 12, 1);
    SCORE_FILE file = M_Read(&chunks);
    Saves_LoadClears(&file, m_Clears);
    CHECK_EQ_INT(m_Clears[1].no_continues[0], 10);
    Saves_FreeScoreFile(&file);
}

TEST(write_sets_the_header_and_matches_the_original_encryption)
{
    M_ResetRecords();
    uint8_t previous_bytes[M_HEADER_SIZE] = { 0x77 };
    previous_bytes[7] = 0x88;
    previous_bytes[0xc] = 0x99;
    previous_bytes[0xf] = 0xaa;
    const SCORE_FILE previous = { previous_bytes, M_HEADER_SIZE };
    size_t size;
    uint8_t *const data = M_Write(&previous, 0x9c, 0x3e, &size);
    SCORE_FILE file = M_ReadBytes(data, size);
    const uint8_t *const header = file.data;
    CHECK_EQ_INT(header[0], 0x77);
    CHECK_EQ_INT(header[1], 0x9c);
    CHECK_EQ_INT(M_Get16(header, 4), 0xb);
    CHECK_EQ_INT(header[6], 0x3e);
    CHECK_EQ_INT(header[7], 0x88);
    CHECK_EQ_INT(M_Get32(header, 8), M_HEADER_SIZE);
    CHECK_EQ_INT(M_Get32(header, 0xc), 0xaa000099);
    CHECK_EQ_INT(M_Get32(header, 0x10), file.size);
    CHECK_EQ_INT(M_Get32(header, 0x14), file.size - M_HEADER_SIZE);
    CHECK_EQ_INT(M_Get32(header, 0x18), size - M_HEADER_SIZE);

    M_BYTES expected = { .size = (int32_t)size };
    memcpy(expected.data, data, size);
    uint8_t key = 0;
    for (int32_t i = 2; i < expected.size; i++) {
        key = (uint8_t)(key + expected.data[i - 1]);
        key = (uint8_t)(((key & 0xe0) >> 5) | ((key & 0x1f) << 3));
        expected.data[i] ^= key;
    }
    uint16_t checksum = 0;
    for (int32_t i = 4; i < expected.size; i++) {
        checksum = (uint16_t)(checksum + expected.data[i]);
    }
    CHECK_EQ_INT(M_Get16(expected.data, 2), checksum);
    M_Encrypt(expected.data, expected.size);
    CHECK(memcmp(expected.data, data, size) == 0);
    Saves_FreeScoreFile(&file);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(write_lays_out_every_chunk_in_order)
{
    M_ResetRecords();
    m_Cards[7].header.magic = SPELL_CARD_MAGIC;
    m_Cards[7].index = 99;
    m_Practice[2][3][1].score = 4242;
    SCORE_FILE file = M_WriteAndRead();
    const uint8_t *chunk = file.data + M_HEADER_SIZE;
    const char *const order[] = {
        "TH7K", "CLRD", "CLRD", "CLRD", "CLRD", "CLRD",
        "CLRD", "CATK", "PSCR", "LSNM", "PLST", "VRSM",
    };
    const uint32_t sizes[] = {
        12, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x78, 0x18, 0x18, 0x160, 0x1c,
    };
    for (int32_t i = 0; i < 12; i++) {
        CHECK(memcmp(chunk, order[i], 4) == 0);
        CHECK_EQ_INT(M_Get16(chunk, 4), sizes[i]);
        CHECK_EQ_INT(M_Get16(chunk, 6), sizes[i]);
        CHECK_EQ_INT(chunk[8], 1);
        chunk += sizes[i];
    }
    CHECK(chunk == file.data + file.size);
    const uint8_t *const card = chunk - 0x1c - 0x160 - 0x18 - 0x18 - 0x78;
    CHECK_EQ_INT(M_Get16(card, 0x28), 7);
    const uint8_t *const version = chunk - 0x1c;
    CHECK(memcmp(version + 12, "0100b", 6) == 0);
    CHECK_EQ_INT(M_Get32(version, 20), EXE_SIZE);
    CHECK_EQ_INT(M_Get32(version, 24), EXE_CHECKSUM);
    Saves_FreeScoreFile(&file);
}

TEST(write_saves_the_first_ten_scores_but_not_defaults)
{
    M_ResetRecords();
    HIGH_SCORE entry = {
        .magic = HIGH_SCORE_MAGIC,
        .is_new = true,
        .score = 85000,
        .shot = 9,
        .difficulty = 9,
        .stage = 99,
        .continues_used = 3,
    };
    Saves_InsertScore(&m_Lists[3][2], &entry);
    entry.score = 5000;
    Saves_InsertScore(&m_Lists[3][2], &entry);
    SCORE_FILE file = M_WriteAndRead();
    const uint8_t *const chunk = file.data + M_HEADER_SIZE + 12;
    CHECK(memcmp(chunk, "HSCR", 4) == 0);
    CHECK_EQ_INT(chunk[9], 0);
    CHECK(memcmp(chunk + 0x28, "CLRD", 4) == 0);
    SCORE_LIST list = {};
    Saves_LoadHighScores(&file, &list, 2, 3);
    CHECK_EQ_INT(list.count, 1);
    CHECK_EQ_INT(list.entries[0].score, 85000);
    CHECK_EQ_INT(list.entries[0].stage, 99);
    CHECK_EQ_INT(list.entries[0].continues_used, 3);
    CHECK(!list.entries[0].is_new);
    Saves_FreeScoreFile(&file);
}

TEST(write_then_read_round_trips_every_record)
{
    M_ResetRecords();
    HIGH_SCORE entry = {
        .magic = HIGH_SCORE_MAGIC,
        .score = 12345678,
        .slowdown = 2.5f,
        .stage = 4,
        .reserved = { 1, 2 },
        .continues_used = 1,
        .reserved_end = 7,
    };
    memcpy(entry.name, "ROUND   ", 9);
    memcpy(entry.date, "02/29", 6);
    Saves_InsertScore(&m_Lists[5][1], &entry);
    m_Clears[3].no_continues[4] = 99;
    m_Clears[3].reserved[1] = 0x55;
    m_Practice[3][5][2].score = 4242;
    m_Practice[3][5][2].play_count = 17;
    SPELL_CARD_RECORD *const card = &m_Cards[0x8c];
    card->header.magic = SPELL_CARD_MAGIC;
    card->header.reserved[2] = 0x66;
    card->max_bonus[2] = 123456;
    card->checksum = 0x99;
    memcpy(card->name, "Last\0\x12", 6);
    card->attempts[6] = 12;
    card->captures[2] = 9;
    m_LastName.name[0] = 'Z';
    m_PlayStats.run_milliseconds = 999;
    m_PlayStats.counts[6].practices = 31;
    m_PlayStats.counts[2].plays[3] = 8;
    SCORE_FILE file = M_WriteAndRead();

    SCORE_LIST list;
    Saves_InitScoreList(&list, 5);
    Saves_LoadHighScores(&file, &list, 1, 5);
    HIGH_SCORE expected = entry;
    expected.difficulty = 5;
    expected.shot = 1;
    CHECK(memcmp(&list.entries[0], &expected, sizeof(expected)) == 0);
    CHECK_EQ_INT(list.entries[1].magic, HIGH_SCORE_DEFAULT_MAGIC);
    CLEAR_RECORD clears[SCORE_SHOT_COUNT];
    Saves_LoadClears(&file, clears);
    CHECK(memcmp(clears, m_Clears, sizeof(clears)) == 0);
    static PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                                   [SCORE_PRACTICE_DIFFICULTY_COUNT];
    Saves_LoadPractice(&file, practice);
    CHECK(memcmp(practice, m_Practice, sizeof(practice)) == 0);
    static SPELL_CARD_RECORD cards[SPELL_CARD_COUNT];
    memset(cards, 0, sizeof(cards));
    Saves_LoadSpellCards(&file, cards);
    SPELL_CARD_RECORD expected_card = *card;
    expected_card.header.size = 0x78;
    expected_card.header.size2 = 0x78;
    expected_card.header.version = 1;
    expected_card.index = 0x8c;
    CHECK(memcmp(&cards[0x8c], &expected_card, sizeof(expected_card)) == 0);
    CHECK_EQ_INT(cards[0x8b].header.magic, 0);
    LAST_NAME_RECORD name;
    CHECK(Saves_CopyLastName(&file, &name));
    CHECK(memcmp(&name, &m_LastName, sizeof(name)) == 0);
    PLAY_STATS_RECORD stats;
    Saves_CopyPlayStats(&file, &stats);
    CHECK(memcmp(&stats, &m_PlayStats, sizeof(stats)) == 0);
    Saves_FreeScoreFile(&file);
}
