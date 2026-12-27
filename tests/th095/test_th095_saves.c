#include "tests/test.h"
#include "tests/test_dir.h"
#include "th095/saves.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/replay_files.h"

#include <stdlib.h>
#include <string.h>

#define M_HEADER_SIZE 0x18
#define M_RECORD_SIZE 0x60
#define M_SETTINGS_SIZE 0x458

static const CRYPT_KEY m_Key = { 0xac, 0x35, 0x10, 0 };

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

static uint32_t M_U32(const uint8_t *const data)
{
    uint32_t value = 0;
    memcpy(&value, data, sizeof(value));
    return value;
}

// Returns the records of the score file in data, decrypted and unpacked,
// from Mem_Alloc, and sets *size to their size.
static uint8_t *M_Unpack(const uint8_t *const data, size_t *const size)
{
    const uint32_t packed_size = M_U32(data + 0x10);
    *size = M_U32(data + 0x14);
    uint8_t *const packed = Mem_Alloc(packed_size);
    CRYPT_KEY key = m_Key;
    key.limit = (int32_t)packed_size;
    Crypt_Decrypt(data + M_HEADER_SIZE, packed_size, &key, packed);
    uint8_t *const records = Mem_AllocZ(*size);
    READER reader;
    Reader_OpenBuffer(&reader, packed, packed_size, nullptr);
    size_t decoded = 0;
    CHECK(
        Result_Ignore(Lzss_Decode(&reader, records, *size, &decoded, nullptr)));
    Reader_Close(&reader);
    Mem_Free(packed);
    return records;
}

// Packs and encrypts size bytes of records into a score file under a new
// file's header, from Mem_Alloc, and sets *file_size to its size.
static uint8_t *M_Pack(
    const uint8_t *const records, const size_t size, size_t *const file_size)
{
    WRITER packer;
    Writer_OpenBuffer(&packer, &g_HeapAllocator, nullptr);
    Lzss_Encode(records, size, &packer);
    size_t packed_size = 0;
    uint8_t *const packed = Writer_TakeBuffer(&packer, &packed_size);
    CHECK(Result_Ignore(Writer_Close(&packer)));
    *file_size = M_HEADER_SIZE + packed_size;
    uint8_t *const data = Mem_AllocZ(*file_size);
    const uint32_t header[] = {
        0x35394854, (uint32_t)*file_size,  2,
        0x102,      (uint32_t)packed_size, (uint32_t)size,
    };
    memcpy(data, header, sizeof(header));
    CRYPT_KEY key = m_Key;
    key.limit = (int32_t)packed_size;
    Crypt_Encrypt(packed, packed_size, &key, data + M_HEADER_SIZE);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    return data;
}

// Writes m_File with the first record saved, unpacks it, lets edit change
// the records, and reads the result into m_Read. Returns whether it read.
static bool M_ReadEdited(void (*const edit)(uint8_t *records))
{
    size_t size = 0;
    uint8_t *const data = M_Write(&m_File, &size);
    size_t records_size = 0;
    uint8_t *const records = M_Unpack(data, &records_size);
    edit(records);
    size_t edited_size = 0;
    uint8_t *const edited = M_Pack(records, records_size, &edited_size);
    const bool read = Result_Ignore(M_Read(edited, edited_size));
    Mem_Free(edited);
    Mem_Free(records);
    Allocator_Free(&g_HeapAllocator, data, size);
    return read;
}

static void M_SetUpOneRecord(void)
{
    Saves_ResetScoreFile(&m_File);
    m_File.records[3].saved = true;
    m_File.records[3].high_score = 1234;
}

TEST(a_new_file_holds_no_record_and_a_blank_replay_name)
{
    Saves_ResetScoreFile(&m_File);
    CHECK_EQ_STR((const char *)m_File.settings.replay_name, "        ");
    CHECK_EQ_INT(m_File.flags, 0x102);
    for (int32_t i = 0; i < SCORE_SCENE_SLOT_COUNT; i++) {
        CHECK(!m_File.records[i].saved);
    }
}

TEST(levels_count_their_scenes)
{
    CHECK_EQ_INT(Saves_CountScenes(0), 6);
    CHECK_EQ_INT(Saves_CountScenes(3), 9);
    CHECK_EQ_INT(Saves_CountScenes(SCORE_LEVEL_EXTRA), 8);
}

TEST(every_saved_record_round_trips_through_the_file)
{
    Saves_ResetScoreFile(&m_File);
    m_File.flags = 0x123;
    SCORE_RECORD *const first = &m_File.records[0];
    first->saved = true;
    first->high_score = 4567;
    first->best_shot.score = 890;
    first->best_shot.boss_rate = 1.5f;
    first->best_shot.flags = 0x80001;
    first->best_shot_time = 0x45000000;
    first->best_shot_checksum = -7;
    first->attempts = 12;
    first->high_score_slowdown = 2.5f;
    first->flags = SCORE_RECORD_CAPTURED | 0x100;
    first->reserved_54[11] = 9;
    SCORE_RECORD *const last = &m_File.records[SCORE_SCENE_SLOT_COUNT - 1];
    last->saved = true;
    last->best_shot_slowdown = 0.25f;
    m_File.settings.last_level = 11;
    m_File.settings.last_scene = 8;
    m_File.settings.label_cursors[7] = 3;
    m_File.settings.random[511] = 0xbeef;

    size_t size = 0;
    uint8_t *const data = M_Write(&m_File, &size);
    CHECK_EQ_INT(data[0], 'T');
    CHECK_EQ_INT(M_U32(data + 4), size);
    CHECK_EQ_INT(M_U32(data + 0x14), 2 * M_RECORD_SIZE + M_SETTINGS_SIZE);
    CHECK(Result_Ignore(M_Read(data, size)));
    CHECK(memcmp(&m_Read, &m_File, sizeof(m_File)) == 0);
    Allocator_Free(&g_HeapAllocator, data, size);
}

static void M_BreakChecksum(uint8_t *const records)
{
    records[0x10]++;
}

TEST(a_record_with_a_bad_checksum_is_skipped)
{
    M_SetUpOneRecord();
    CHECK(M_ReadEdited(M_BreakChecksum));
    CHECK(!m_Read.records[3].saved);
    CHECK_EQ_INT(m_Read.records[3].high_score, 0);
}

// Moves the record to scene 120 and fixes its checksum.
static void M_MoveOutOfRange(uint8_t *const records)
{
    uint32_t checksum = M_U32(records + 8);
    checksum += SCORE_SCENE_SLOT_COUNT - 3;
    const int32_t scene = SCORE_SCENE_SLOT_COUNT;
    memcpy(records + 8, &checksum, sizeof(checksum));
    memcpy(records + 0xc, &scene, sizeof(scene));
}

TEST(a_record_out_of_range_is_skipped)
{
    M_SetUpOneRecord();
    CHECK(M_ReadEdited(M_MoveOutOfRange));
    for (int32_t i = 0; i < SCORE_SCENE_SLOT_COUNT; i++) {
        CHECK(!m_Read.records[i].saved);
    }
}

static void M_BreakTag(uint8_t *const records)
{
    records[M_RECORD_SIZE] = 'X';
}

TEST(an_unknown_record_fails_and_keeps_the_records_before_it)
{
    M_SetUpOneRecord();
    m_File.flags = 0x123;
    CHECK(!M_ReadEdited(M_BreakTag));
    CHECK(m_Read.records[3].saved);
    CHECK_EQ_INT(m_Read.flags, 0x102);
}

static void M_BreakSize(uint8_t *const records)
{
    const uint32_t size = 0x1000;
    memcpy(records + M_RECORD_SIZE + 4, &size, sizeof(size));
}

TEST(a_record_reaching_past_the_data_fails)
{
    M_SetUpOneRecord();
    CHECK(!M_ReadEdited(M_BreakSize));
}

TEST(a_file_without_the_magic_keeps_the_defaults)
{
    M_SetUpOneRecord();
    m_File.flags = 0x123;
    size_t size = 0;
    uint8_t *const data = M_Write(&m_File, &size);
    data[0] = 'X';
    CHECK(!Result_Ignore(M_Read(data, size)));
    CHECK_EQ_INT(m_Read.flags, 0x102);
    CHECK(!m_Read.records[3].saved);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(a_file_cut_short_fails)
{
    M_SetUpOneRecord();
    size_t size = 0;
    uint8_t *const data = M_Write(&m_File, &size);
    CHECK(!Result_Ignore(M_Read(data, size / 2)));
    CHECK(!Result_Ignore(M_Read(data, 10)));
    Allocator_Free(&g_HeapAllocator, data, size);
}

// Reads the score file that the original wrote at $TH095_SCORE_FILE and
// writes it back byte for byte.
TEST(a_score_file_of_the_original_writes_back_the_same)
{
    const char *const path = getenv("TH095_SCORE_FILE");
    if (path == nullptr || path[0] == '\0') {
        TEST_SKIP("TH095_SCORE_FILE names no scoreth095.dat of th095 1.02a");
    }
    READER reader;
    CHECK(Result_Log(Reader_OpenFile(&reader, path), LOG_LEVEL_ERROR));
    const size_t size = Reader_Size(&reader);
    uint8_t *const original = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    Reader_Close(&reader);
    CHECK(Result_Log(M_Read(original, size), LOG_LEVEL_ERROR));
    size_t written_size = 0;
    uint8_t *const written = M_Write(&m_Read, &written_size);
    CHECK_EQ_INT(written_size, size);
    CHECK(memcmp(written, original, size) == 0);
    Allocator_Free(&g_HeapAllocator, written, written_size);
    Allocator_Free(&g_HeapAllocator, original, size);
}

static void M_SetUp(const char *const user_dir)
{
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, user_dir)));
    Saves_Load();
}

static void M_TearDown(void)
{
    Saves_Free();
    NullHost_CloseFiles();
}

TEST(put_records_are_written_after_the_tick_and_read_back)
{
    char *const directory = TestDir_Prepare("score_file");
    char *const path = TestDir_Join(directory, "scoreth095.dat");
    M_SetUp(directory);
    SCORE_FILE *const file = &m_File;
    Saves_LoadScoreRecords(file->records, &file->settings);
    file->records[42].saved = true;
    file->records[42].attempts = 5;
    Saves_PutScoreRecords(file->records, &file->settings);
    CHECK(!File_Exists(path));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(File_Exists(path));
    M_TearDown();
    M_SetUp(directory);
    Saves_LoadScoreRecords(m_Read.records, &m_Read.settings);
    CHECK_EQ_INT(m_Read.records[42].attempts, 5);
    CHECK(
        memcmp(&m_Read.settings, &file->settings, sizeof(file->settings)) == 0);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

// Returns a replay of level 2 scene 3 by "AYA", without inputs, from
// g_HeapAllocator.
static uint8_t *M_MakeReplay(size_t *const size)
{
    uint8_t body[REPLAY_RECORD_SIZE] = {};
    body[2] = 1;
    body[3] = 2;
    memcpy(body + 7, "AYA     ", 9);
    const REPLAY_FILE file = { .body = body, .body_size = sizeof(body) };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
    *size = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const taken = Writer_TakeBuffer(&writer, &capacity);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    uint8_t *const data = Mem_Dup(taken, *size);
    Allocator_Free(&g_HeapAllocator, taken, capacity);
    return data;
}

TEST(a_put_replay_fills_its_slot_and_is_written_after_the_tick)
{
    char *const directory = TestDir_Prepare("replay_slot");
    char *const path = TestDir_Join(directory, "replay/th95_03.rpy");
    M_SetUp(directory);
    CHECK(!Saves_GetSlot(2)->valid);
    char *const slot_path = Saves_GetSlotPath(2);
    CHECK_EQ_STR(slot_path, "replay/th95_03.rpy");
    size_t size = 0;
    uint8_t *const data = M_MakeReplay(&size);
    Saves_PutReplayFile(slot_path, data, size);
    CHECK(Saves_GetSlot(2)->valid);
    CHECK_EQ_STR(Saves_GetSlot(2)->summary.name, "AYA     ");
    CHECK(ReplayFiles_Find(slot_path, &size) != nullptr);
    CHECK(!File_Exists(path));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(File_Exists(path));
    M_TearDown();
    CHECK(ReplayFiles_Find(slot_path, &size) == nullptr);
    M_SetUp(directory);
    const SAVED_REPLAY *const replay = Saves_GetSlot(2);
    CHECK(replay->valid);
    CHECK_EQ_STR(replay->path, slot_path);
    CHECK_EQ_INT(replay->summary.level, 1);
    CHECK_EQ_INT(replay->summary.scene, 2);
    CHECK(!Saves_GetSlot(0)->valid);
    M_TearDown();
    Mem_Free(slot_path);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(user_replays_follow_the_numbered_ones_in_name_order)
{
    char *const directory = TestDir_Prepare("replay_user");
    char *const replay_dir = TestDir_Join(directory, "replay");
    CHECK(Result_Log(File_MakeDir(replay_dir), LOG_LEVEL_ERROR));
    const char *const names[] = {
        "th95_udbbbb.rpy",
        "th95_udaaaa.rpy",
        "th95_01x.rpy",
    };
    for (size_t i = 0; i < 3; i++) {
        char *const path = TestDir_Join(replay_dir, names[i]);
        size_t size = 0;
        uint8_t *const data = M_MakeReplay(&size);
        TestDir_Write(path, data, size);
        Mem_Free(data);
        Mem_Free(path);
    }
    M_SetUp(directory);
    const SAVED_REPLAY *const first = Saves_GetSlot(SAVED_REPLAY_SLOT_COUNT);
    CHECK(first->valid);
    CHECK_EQ_STR(first->path, "replay/th95_udaaaa.rpy");
    CHECK_EQ_INT(first->summary.scene, 2);
    size_t size = 0;
    CHECK(ReplayFiles_Find(first->path, &size) != nullptr);
    const SAVED_REPLAY *const second =
        Saves_GetSlot(SAVED_REPLAY_SLOT_COUNT + 1);
    CHECK_EQ_STR(second->path, "replay/th95_udbbbb.rpy");
    CHECK(!Saves_GetSlot(SAVED_REPLAY_SLOT_COUNT + 2)->valid);
    CHECK(!Saves_GetSlot(0)->valid);
    M_TearDown();
    CHECK(ReplayFiles_Find("replay/th95_udaaaa.rpy", &size) == nullptr);
    Mem_Free(replay_dir);
    Mem_Free(directory);
}

static uint8_t m_Pixels[4 * 3 * 3];

// Fills shot with a 4x3 BGR24 photo of scene of level, both from 1.
static void M_MakeBestShot(
    BEST_SHOT *const shot, const uint16_t level, const uint16_t scene)
{
    for (size_t i = 0; i < sizeof(m_Pixels); i++) {
        m_Pixels[i] = (uint8_t)(i * 7);
    }
    *shot = (BEST_SHOT) {
        .format = BEST_SHOT_FORMAT_COMMENT_PIXELS,
        .bytes_per_pixel = 3,
        .level = level,
        .scene = scene,
        .version = 0x102,
        .width = 4,
        .height = 3,
        .score = 98765,
        .slowdown = 12.5f,
        .pixels = m_Pixels,
    };
    memcpy(shot->comment, "comment", 8);
}

static uint8_t *M_ReadDisk(const char *const path, size_t *const size)
{
    READER reader;
    CHECK(Result_Log(Reader_OpenFile(&reader, path), LOG_LEVEL_ERROR));
    *size = Reader_Size(&reader);
    uint8_t *const data = Mem_Alloc(*size);
    Reader_ReadBytes(&reader, data, *size);
    Reader_Close(&reader);
    return data;
}

TEST(a_put_best_shot_is_written_after_the_tick_and_read_back)
{
    char *const directory = TestDir_Prepare("best_shot");
    char *const path = TestDir_Join(directory, "bestshot/bs_02_3.dat");
    M_SetUp(directory);
    BEST_SHOT shot;
    M_MakeBestShot(&shot, 2, 3);
    Saves_PutBestShot(&shot);
    CHECK(!File_Exists(path));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const data = M_ReadDisk(path, &size);
    CHECK(memcmp(data, "BSTS\x02\x03\x02\x00\x03\x00\x02\x01\x04", 13) == 0);
    CHECK(memcmp(data + 0x18, "comment", 8) == 0);
    Mem_Free(data);
    M_TearDown();
    M_SetUp(directory);
    BEST_SHOT read;
    CHECK(Result_Log(Saves_GetBestShot(1, 2, &read), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(read.score, 98765);
    CHECK(read.slowdown == 12.5f);
    CHECK(memcmp(read.comment, shot.comment, sizeof(shot.comment)) == 0);
    CHECK(memcmp(read.pixels, m_Pixels, sizeof(m_Pixels)) == 0);
    CHECK_EQ_INT(Saves_ChecksumBestShot(&read), Saves_ChecksumBestShot(&shot));
    Saves_FreeBestShot(&read);
    CHECK(!Result_Ignore(Saves_GetBestShot(1, 3, &read)));
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(an_extra_best_shot_has_its_own_name)
{
    char *const directory = TestDir_Prepare("extra_best_shot");
    char *const path = TestDir_Join(directory, "bestshot/bs_ex_4.dat");
    M_SetUp(directory);
    BEST_SHOT shot;
    M_MakeBestShot(&shot, SCORE_LEVEL_EXTRA + 1, 4);
    Saves_PutBestShot(&shot);
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(File_Exists(path));
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(the_checksum_adds_the_words_of_the_header_comment_and_pixels)
{
    BEST_SHOT shot;
    M_MakeBestShot(&shot, 1, 1);
    const int32_t sum = Saves_ChecksumBestShot(&shot);
    shot.pixels[sizeof(m_Pixels) - 1]++;
    CHECK_EQ_INT(Saves_ChecksumBestShot(&shot), sum + 0x1000000);
    shot.comment[PHOTO_COMMENT_BYTES - 4]++;
    CHECK_EQ_INT(Saves_ChecksumBestShot(&shot), sum + 0x1000001);
}

// Writes data to the best shot file of level 1 scene 1, then loads.
static void M_LoadBestShotFile(
    const char *const name, const uint8_t *const data, const size_t size)
{
    char *const directory = TestDir_Prepare(name);
    char *const shots = TestDir_Join(directory, "bestshot");
    char *const path = TestDir_Join(shots, "bs_01_1.dat");
    CHECK(Result_Log(File_MakeDir(shots), LOG_LEVEL_ERROR));
    TestDir_Write(path, data, size);
    M_SetUp(directory);
    Mem_Free(path);
    Mem_Free(shots);
    Mem_Free(directory);
}

// Returns the best shot file of shot, from Mem_Alloc.
static uint8_t *M_BestShotBytes(const BEST_SHOT *const shot, size_t *size)
{
    char *const directory = TestDir_Prepare("best_shot_bytes");
    char *const path = TestDir_Join(directory, "bestshot/bs_01_1.dat");
    M_SetUp(directory);
    Saves_PutBestShot(shot);
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    M_TearDown();
    uint8_t *const data = M_ReadDisk(path, size);
    Mem_Free(path);
    Mem_Free(directory);
    return data;
}

TEST(a_best_shot_without_a_comment_reads_one_of_zeros)
{
    BEST_SHOT shot;
    M_MakeBestShot(&shot, 1, 1);
    size_t size = 0;
    uint8_t *const data = M_BestShotBytes(&shot, &size);
    data[4] = BEST_SHOT_FORMAT_PIXELS;
    memmove(
        data + 0x18, data + 0x18 + PHOTO_COMMENT_BYTES,
        size - 0x18 - PHOTO_COMMENT_BYTES);
    M_LoadBestShotFile("best_shot_pixels", data, size - PHOTO_COMMENT_BYTES);
    BEST_SHOT read;
    CHECK(Result_Log(Saves_GetBestShot(0, 0, &read), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(read.comment[0], 0);
    CHECK(memcmp(read.pixels, m_Pixels, sizeof(m_Pixels)) == 0);
    Saves_FreeBestShot(&read);
    M_TearDown();
    Mem_Free(data);
}

TEST(a_best_shot_without_the_magic_or_cut_short_fails)
{
    BEST_SHOT shot;
    M_MakeBestShot(&shot, 1, 1);
    size_t size = 0;
    uint8_t *const data = M_BestShotBytes(&shot, &size);
    BEST_SHOT read;
    M_LoadBestShotFile("best_shot_cut", data, 0x20);
    CHECK(!Result_Ignore(Saves_GetBestShot(0, 0, &read)));
    CHECK(read.pixels == nullptr);
    M_TearDown();
    data[0] = 'X';
    M_LoadBestShotFile("best_shot_magic", data, size);
    CHECK(!Result_Ignore(Saves_GetBestShot(0, 0, &read)));
    M_TearDown();
    Mem_Free(data);
}
