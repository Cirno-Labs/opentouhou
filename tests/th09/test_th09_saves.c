#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "th09/replay.h"
#include "th09/saves.h"

#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_HEADER_SIZE 0x18
#define M_EXE_SIZE 685056
#define M_EXE_CHECKSUM 0xabee4c8f
#define M_HIGH_SCORE_SIZE 0x2c
#define M_PLAY_STATS_SIZE 0x1fc
// The size of every high score list.
#define M_HIGH_SCORES_SIZE (400 * M_HIGH_SCORE_SIZE)

typedef struct {
    uint8_t data[0x8000];
    int32_t size;
} M_BYTES;

static const CRYPT_KEY m_ScoreKey = { 0x3a, 0xcd, 0x100, 0xc00 };

static HIGH_SCORE_LIST m_Lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT];
static LAST_NAME m_LastName;
static PLAY_STATS m_PlayStats;

static uint8_t *M_TakeBuffer(WRITER *const writer, size_t *const size)
{
    uint8_t *const data = Writer_TakeBuffer(writer, size);
    Result_Ignore(Writer_Close(writer));
    return data;
}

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

static void M_PutText(M_BYTES *const bytes, const char *const text)
{
    const size_t length = strlen(text) + 1;
    memcpy(bytes->data + bytes->size, text, length);
    bytes->size += (int32_t)length;
}

// Puts count bytes that count up from seed.
static void M_PutPattern(
    M_BYTES *const bytes, const int32_t count, const uint32_t seed)
{
    for (int32_t i = 0; i < count; i++) {
        M_Put8(bytes, seed + (uint32_t)i);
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
    M_Put8(bytes, 0);
    M_Put16(bytes, 0);
}

static void M_Start(M_BYTES *const bytes)
{
    memset(bytes, 0, sizeof(*bytes));
    M_PutChunkHeader(bytes, "TH9K", 12, 1);
}

// Puts a high score with every byte set, as the original writes it.
static void M_PutHighScore(
    M_BYTES *const bytes, const uint32_t score, const int32_t character,
    const int32_t difficulty, const int32_t rank)
{
    M_Put32(bytes, HIGH_SCORE_MAGIC);
    M_Put16(bytes, M_HIGH_SCORE_SIZE);
    M_Put16(bytes, M_HIGH_SCORE_SIZE);
    M_Put8(bytes, 2);
    M_Put8(bytes, 1);
    M_PutPattern(bytes, 2, 0xa0);
    M_Put32(bytes, score);
    M_Put32(bytes, 0x3f800000); // 1.0f
    M_Put8(bytes, (uint32_t)character);
    M_Put8(bytes, (uint32_t)difficulty);
    M_Put8(bytes, (uint32_t)rank);
    M_Put8(bytes, 0x17);
    M_PutText(bytes, "PLAYER 1");
    M_PutText(bytes, "08/14");
    M_PutPattern(bytes, 5, score);
}

// Puts every entry of every list, as SaveScoreDat copies the tables.
static void M_PutHighScores(M_BYTES *const bytes)
{
    for (int32_t c = 0; c < SCORE_CHARACTER_COUNT; c++) {
        for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
            for (int32_t r = 0; r < HIGH_SCORE_LIST_SIZE; r++) {
                const uint32_t score =
                    (uint32_t)(900000 - r * 1000 + c * 10 + d);
                M_PutHighScore(bytes, score, c, d, r);
            }
        }
    }
}

static void M_PutLastName(M_BYTES *const bytes, const char letter)
{
    M_PutChunkHeader(bytes, "LSNM", 0x18, 1);
    char name[12] = "AAAAAAAA";
    name[0] = letter;
    memcpy(bytes->data + bytes->size, name, sizeof(name));
    bytes->size += (int32_t)sizeof(name);
}

static void M_PutPlayStats(M_BYTES *const bytes, const uint32_t hours)
{
    M_PutChunkHeader(bytes, "PLST", M_PLAY_STATS_SIZE, 3);
    M_Put32(bytes, 1);
    M_PutPattern(bytes, 12, 2);
    M_Put32(bytes, hours);
    M_PutPattern(bytes, 12, 3);
    M_PutPattern(bytes, PLAY_STATS_BGM_COUNT + 3 * SCORE_CHARACTER_COUNT, 1);
    const int32_t clears = SCORE_CHARACTER_COUNT * PLAY_STATS_CLEAR_SLOT_COUNT;
    for (int32_t i = 0; i < clears; i++) {
        M_Put32(bytes, (uint32_t)i);
    }
}

static void M_PutVersion(M_BYTES *const bytes)
{
    M_PutChunkHeader(bytes, "VRSM", 0x1c, 1);
    M_PutText(bytes, "0150a");
    M_Put16(bytes, 0);
    M_Put32(bytes, M_EXE_SIZE);
    M_Put32(bytes, M_EXE_CHECKSUM);
}

// Puts the chunks in the order of m_Order, which a byte-identical write
// takes.
static const SAVES_CHUNK m_Order[SAVES_CHUNK_COUNT] = {
    SAVES_CHUNK_PLAY_STATS,
    SAVES_CHUNK_HIGH_SCORES,
    SAVES_CHUNK_LAST_NAME,
};

static void M_PutEveryChunk(M_BYTES *const bytes)
{
    M_Start(bytes);
    M_PutPlayStats(bytes, 7);
    M_PutHighScores(bytes);
    M_PutLastName(bytes, 'N');
    M_PutVersion(bytes);
}

// Applies the running XOR key as SaveScoreDat does.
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

// Packs chunks behind a header of version as SaveScoreDat lays the file
// out, and encrypts it, then with the block cipher when outer is set.
static void M_SealWith(
    const M_BYTES *const chunks, const uint8_t version, const bool outer,
    M_BYTES *const out)
{
    memset(out, 0, sizeof(*out));
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Lzss_Encode(chunks->data, (size_t)chunks->size, &writer);
    size_t packed = 0;
    uint8_t *const body = M_TakeBuffer(&writer, &packed);
    static uint8_t data[sizeof(out->data)];
    memset(data, 0, sizeof(data));
    memcpy(data + M_HEADER_SIZE, body, packed);
    Allocator_Free(&g_HeapAllocator, body, packed);
    const int32_t size = M_HEADER_SIZE + (int32_t)packed;
    data[0] = 0x77;
    data[1] = 0x5a;
    data[4] = version;
    data[6] = 0x3e;
    data[7] = 0x88;
    data[8] = M_HEADER_SIZE;
    const uint32_t fields[] = {
        (uint32_t)(M_HEADER_SIZE + chunks->size),
        (uint32_t)chunks->size,
        (uint32_t)packed,
    };
    for (int32_t i = 0; i < 3; i++) {
        for (int32_t b = 0; b < 4; b++) {
            data[0xc + 4 * i + b] = (uint8_t)(fields[i] >> (8 * b));
        }
    }
    uint16_t checksum = 0;
    for (int32_t i = 4; i < size; i++) {
        checksum = (uint16_t)(checksum + data[i]);
    }
    data[2] = (uint8_t)checksum;
    data[3] = (uint8_t)(checksum >> 8);
    M_Encrypt(data, size);
    out->size = size;
    if (outer) {
        Crypt_Encrypt(data, (size_t)size, &m_ScoreKey, out->data);
    } else {
        memcpy(out->data, data, (size_t)size);
    }
}

static void M_Seal(const M_BYTES *const chunks, M_BYTES *const out)
{
    M_SealWith(chunks, 4, true, out);
}

static SCORE_FILE M_ReadBytes(const uint8_t *const data, const size_t size)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    SCORE_FILE file;
    CHECK(Result_Log(Saves_LoadScoreFile(&reader, &file), LOG_LEVEL_ERROR));
    return file;
}

static SCORE_FILE M_Read(const M_BYTES *const chunks)
{
    static M_BYTES sealed;
    M_Seal(chunks, &sealed);
    return M_ReadBytes(sealed.data, (size_t)sealed.size);
}

static bool M_ReadFails(const M_BYTES *const bytes)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes->data, (size_t)bytes->size, nullptr);
    SCORE_FILE file;
    const RESULT result = Saves_LoadScoreFile(&reader, &file);
    const bool failed = !IS_OK(result);
    Result_Ignore(result);
    CHECK(file.data == nullptr);
    Saves_FreeScoreFile(&file);
    return failed;
}

static bool M_ChunksFail(const M_BYTES *const chunks)
{
    static M_BYTES sealed;
    M_Seal(chunks, &sealed);
    return M_ReadFails(&sealed);
}

static void M_LoadRecords(const SCORE_FILE *const file)
{
    memset(&m_PlayStats, 0, sizeof(m_PlayStats));
    Saves_LoadHighScoreLists(file, m_Lists);
    Saves_LoadLastName(file, &m_LastName);
    Saves_LoadPlayStats(file, &m_PlayStats);
}

static uint8_t *M_Write(
    const SCORE_FILE *const previous, const SAVES_CHUNK *const order,
    const uint8_t key, const uint8_t random, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const SAVES_PROGRESS progress = {
        .last_name = &m_LastName,
        .play_stats = &m_PlayStats,
    };
    Saves_WriteScoreFile(
        &writer, previous, m_Lists, &progress, order, key, random);
    return M_TakeBuffer(&writer, size);
}

// Writes the records and reads the file back.
static SCORE_FILE M_WriteAndRead(void)
{
    const SCORE_FILE previous = {};
    size_t size = 0;
    uint8_t *const data = M_Write(&previous, m_Order, 0x12, 0x34, &size);
    const SCORE_FILE file = M_ReadBytes(data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    return file;
}

TEST(read_unpacks_a_file_with_every_chunk)
{
    static M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    SCORE_FILE file = M_Read(&chunks);
    CHECK_EQ_INT(file.size, M_HEADER_SIZE + chunks.size);
    CHECK(memcmp(file.data + M_HEADER_SIZE, chunks.data, chunks.size) == 0);
    M_LoadRecords(&file);
    const HIGH_SCORE *const entry = &m_Lists[2][11].entries[3];
    CHECK_EQ_INT(entry->score, 900000 - 3000 + 110 + 2);
    CHECK_EQ_INT(entry->character, 11);
    CHECK_EQ_INT(entry->rank, 3);
    CHECK_EQ_INT(entry->is_new, 1);
    CHECK_EQ_STR((const char *)entry->name, "PLAYER 1");
    CHECK_EQ_STR(entry->date, "08/14");
    CHECK_EQ_INT(m_LastName.name[0], 'N');
    CHECK_EQ_INT(m_PlayStats.play_hours, 7);
    CHECK_EQ_INT(m_PlayStats.bgm_heard[0], 1);
    CHECK_EQ_INT(m_PlayStats.extra_open[0], 1 + 0x20 + 0x20);
    CHECK_EQ_INT(m_PlayStats.clears[15][5], 95);
    Saves_FreeScoreFile(&file);
}

TEST(a_file_read_and_written_again_is_byte_identical)
{
    static M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    static M_BYTES sealed;
    M_Seal(&chunks, &sealed);
    SCORE_FILE file = M_ReadBytes(sealed.data, (size_t)sealed.size);
    M_LoadRecords(&file);
    size_t size = 0;
    uint8_t *const data =
        M_Write(&file, m_Order, file.data[1], file.data[6], &size);
    CHECK_EQ_INT(size, sealed.size);
    CHECK(memcmp(data, sealed.data, size) == 0);
    Allocator_Free(&g_HeapAllocator, data, size);
    Saves_FreeScoreFile(&file);
}

TEST(the_block_cipher_wraps_the_file)
{
    static M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    static M_BYTES plain;
    M_SealWith(&chunks, 4, false, &plain);
    CHECK(M_ReadFails(&plain));
}

TEST(read_rejects_a_short_or_truncated_file)
{
    static M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    static M_BYTES sealed;
    M_Seal(&chunks, &sealed);
    sealed.size = M_HEADER_SIZE - 1;
    CHECK(M_ReadFails(&sealed));
}

TEST(read_rejects_a_wrong_checksum)
{
    static M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    static M_BYTES sealed;
    M_Seal(&chunks, &sealed);
    sealed.data[sealed.size - 1] ^= 1;
    CHECK(M_ReadFails(&sealed));
}

TEST(read_rejects_the_file_version_of_another_game)
{
    static M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    static M_BYTES sealed;
    M_SealWith(&chunks, 1, true, &sealed);
    CHECK(M_ReadFails(&sealed));
}

TEST(read_rejects_a_file_without_a_version_1_th9k)
{
    static M_BYTES chunks;
    memset(&chunks, 0, sizeof(chunks));
    M_PutChunkHeader(&chunks, "TH8K", 12, 1);
    M_PutLastName(&chunks, 'A');
    CHECK(M_ChunksFail(&chunks));
    memset(&chunks, 0, sizeof(chunks));
    M_PutChunkHeader(&chunks, "TH9K", 12, 2);
    CHECK(M_ChunksFail(&chunks));
}

TEST(read_rejects_a_zero_size_chunk)
{
    static M_BYTES chunks;
    M_Start(&chunks);
    M_PutChunkHeader(&chunks, "LSNM", 0, 1);
    CHECK(M_ChunksFail(&chunks));
}

TEST(read_rejects_a_chunk_header_past_the_data)
{
    static M_BYTES chunks;
    M_Start(&chunks);
    M_PutChunkHeader(&chunks, "XXXX", 6, 1);
    CHECK(M_ChunksFail(&chunks));
}

TEST(load_skips_the_chunk_versions_of_other_games)
{
    static M_BYTES chunks;
    M_Start(&chunks);
    const int32_t at = chunks.size;
    M_PutHighScore(&chunks, 5000000, 1, 1, 0);
    chunks.data[at + 8] = 4;
    M_PutChunkHeader(&chunks, "PLST", 0x228, 2);
    M_PutPattern(&chunks, 0x228 - 12, 0);
    SCORE_FILE file = M_Read(&chunks);
    M_LoadRecords(&file);
    CHECK_EQ_INT(m_Lists[1][1].entries[0].score, SCORE_DEFAULT_HIGH_SCORE);
    CHECK_EQ_INT(m_PlayStats.header.magic, 0);
    Saves_FreeScoreFile(&file);
}

TEST(defaults_count_down_from_100000_in_steps_of_20000)
{
    HIGH_SCORE_LIST list;
    Saves_ResetHighScores(&list, 7, 3);
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const entry = &list.entries[i];
        CHECK_EQ_INT(entry->score, 100000 - i * 20000);
        CHECK_EQ_INT(entry->magic, HIGH_SCORE_MAGIC);
        CHECK_EQ_INT(entry->size, M_HIGH_SCORE_SIZE);
        CHECK_EQ_INT(entry->version, 2);
        CHECK_EQ_INT(entry->character, 7);
        CHECK_EQ_INT(entry->difficulty, 3);
        CHECK_EQ_INT(entry->rank, i);
        CHECK_EQ_STR((const char *)entry->name, "No Name ");
        CHECK_EQ_STR(entry->date, "--/--");
    }
}

TEST(insert_places_a_tie_first_and_renumbers_the_ranks)
{
    HIGH_SCORE_LIST list;
    Saves_ResetHighScores(&list, 0, 0);
    HIGH_SCORE entry = { .score = 60000, .rank = 9 };
    CHECK_EQ_INT(Saves_InsertHighScore(&list, &entry), 2);
    CHECK_EQ_INT(list.entries[2].score, 60000);
    CHECK_EQ_INT(list.entries[2].rank, 2);
    CHECK_EQ_INT(list.entries[3].score, 60000);
    CHECK_EQ_INT(list.entries[3].rank, 3);
    CHECK_EQ_INT(list.entries[4].score, 40000);
    CHECK_EQ_INT(list.entries[4].rank, 4);
    entry.score = 19999;
    CHECK_EQ_INT(Saves_InsertHighScore(&list, &entry), HIGH_SCORE_LIST_SIZE);
    CHECK_EQ_INT(list.entries[4].score, 40000);
}

TEST(high_scores_stop_at_an_index_out_of_range)
{
    static M_BYTES chunks;
    M_Start(&chunks);
    M_PutHighScore(&chunks, 5000000, 3, 1, 4);
    M_PutHighScore(&chunks, 6000000, 16, 1, 0);
    M_PutHighScore(&chunks, 7000000, 3, 1, 0);
    SCORE_FILE file = M_Read(&chunks);
    M_LoadRecords(&file);
    CHECK_EQ_INT(m_Lists[1][3].entries[4].score, 5000000);
    CHECK_EQ_INT(m_Lists[1][3].entries[0].score, SCORE_DEFAULT_HIGH_SCORE);
    Saves_FreeScoreFile(&file);
}

TEST(play_stats_take_the_last_record_and_names_the_first)
{
    static M_BYTES chunks;
    M_Start(&chunks);
    M_PutLastName(&chunks, 'A');
    M_PutPlayStats(&chunks, 3);
    M_PutLastName(&chunks, 'B');
    M_PutPlayStats(&chunks, 5);
    SCORE_FILE file = M_Read(&chunks);
    M_LoadRecords(&file);
    CHECK_EQ_INT(m_LastName.name[0], 'A');
    CHECK_EQ_INT(m_PlayStats.play_hours, 5);
    Saves_FreeScoreFile(&file);
    const SCORE_FILE empty = {};
    CHECK(!Saves_LoadLastName(&empty, &m_LastName));
    CHECK_EQ_STR((const char *)m_LastName.name, "        ");
    CHECK_EQ_INT(m_LastName.header.magic, 0x4d4e534c);
}

TEST(load_stops_at_a_record_past_the_data)
{
    static M_BYTES chunks;
    M_Start(&chunks);
    M_PutChunkHeader(&chunks, "PLST", 0x10, 3);
    M_PutPattern(&chunks, 4, 0);
    SCORE_FILE file = M_Read(&chunks);
    M_LoadRecords(&file);
    CHECK_EQ_INT(m_PlayStats.header.magic, 0);
    Saves_FreeScoreFile(&file);
}

TEST(write_keeps_the_header_bytes_of_the_previous_file)
{
    static M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    SCORE_FILE previous = M_Read(&chunks);
    M_LoadRecords(&previous);
    size_t size = 0;
    uint8_t *const data = M_Write(&previous, m_Order, 0x12, 0x34, &size);
    uint8_t *const raw = Mem_Alloc(size);
    Crypt_Decrypt(data, size, &m_ScoreKey, raw);
    CHECK_EQ_INT(raw[0], 0x77);
    CHECK_EQ_INT(raw[1], 0x12);
    Mem_Free(raw);
    SCORE_FILE file = M_ReadBytes(data, size);
    CHECK_EQ_INT(file.data[6], 0x34);
    CHECK_EQ_INT(file.data[7], 0x88);
    CHECK_EQ_INT(M_Get16(file.data, 4), 4);
    CHECK_EQ_INT(M_Get32(file.data, 8), M_HEADER_SIZE);
    Saves_FreeScoreFile(&file);
    Allocator_Free(&g_HeapAllocator, data, size);
    Saves_FreeScoreFile(&previous);
}

TEST(write_lays_out_the_chunks_in_the_order_given)
{
    const SCORE_FILE empty = {};
    M_LoadRecords(&empty);
    memset(&m_PlayStats, 0, sizeof(m_PlayStats));
    m_PlayStats.header.magic = 0x54534c50;
    m_PlayStats.header.size = M_PLAY_STATS_SIZE;
    m_PlayStats.header.size2 = M_PLAY_STATS_SIZE;
    m_PlayStats.header.version = 3;
    const SAVES_CHUNK order[SAVES_CHUNK_COUNT] = {
        SAVES_CHUNK_LAST_NAME,
        SAVES_CHUNK_PLAY_STATS,
        SAVES_CHUNK_HIGH_SCORES,
    };
    size_t size = 0;
    uint8_t *const data = M_Write(&empty, order, 1, 2, &size);
    SCORE_FILE file = M_ReadBytes(data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    const int32_t name = M_HEADER_SIZE + 12;
    const int32_t stats = name + 0x18;
    const int32_t scores = stats + M_PLAY_STATS_SIZE;
    const int32_t version = scores + M_HIGH_SCORES_SIZE;
    CHECK_EQ_INT(M_Get32(file.data, M_HEADER_SIZE), 0x4b394854);
    CHECK_EQ_INT(M_Get32(file.data, name), 0x4d4e534c);
    CHECK_EQ_INT(M_Get32(file.data, stats), 0x54534c50);
    CHECK_EQ_INT(M_Get32(file.data, scores), HIGH_SCORE_MAGIC);
    CHECK_EQ_INT(file.data[scores + M_HIGH_SCORE_SIZE + 0x16], 1);
    CHECK_EQ_INT(file.data[scores + 5 * M_HIGH_SCORE_SIZE + 0x15], 1);
    CHECK_EQ_INT(
        file.data
            [scores + 5 * SCORE_DIFFICULTY_COUNT * M_HIGH_SCORE_SIZE + 0x14],
        1);
    CHECK_EQ_INT(M_Get32(file.data, version), 0x4d535256);
    CHECK_EQ_STR((const char *)file.data + version + 12, "0150a");
    CHECK_EQ_INT(M_Get32(file.data, version + 20), M_EXE_SIZE);
    CHECK_EQ_INT(M_Get32(file.data, version + 24), M_EXE_CHECKSUM);
    CHECK_EQ_INT(file.size, version + 0x1c);
    Saves_FreeScoreFile(&file);
}

TEST(write_then_read_round_trips_every_record)
{
    const SCORE_FILE empty = {};
    M_LoadRecords(&empty);
    m_Lists[4][15].entries[2].score = 123456;
    m_Lists[4][15].entries[2].continues_used = 0x5a;
    m_LastName.name[0] = 'Z';
    m_PlayStats.header.magic = 0x54534c50;
    m_PlayStats.header.size = M_PLAY_STATS_SIZE;
    m_PlayStats.header.version = 3;
    m_PlayStats.play_minutes = 42;
    m_PlayStats.story_open[9] = 1;
    m_PlayStats.clears[9][PLAY_STATS_MATCHES_MET] = 77;
    SCORE_FILE file = M_WriteAndRead();
    static HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT];
    memcpy(lists, m_Lists, sizeof(lists));
    const LAST_NAME name = m_LastName;
    const PLAY_STATS stats = m_PlayStats;
    M_LoadRecords(&file);
    CHECK(memcmp(lists, m_Lists, sizeof(lists)) == 0);
    CHECK(memcmp(&name, &m_LastName, sizeof(name)) == 0);
    CHECK(memcmp(&stats, &m_PlayStats, sizeof(stats)) == 0);
    Saves_FreeScoreFile(&file);
}

static uint8_t *M_ScoreBytes(const uint32_t hours, size_t *const size)
{
    static M_BYTES chunks;
    M_Start(&chunks);
    M_PutHighScore(&chunks, 4000000, 2, 2, 0);
    M_PutPlayStats(&chunks, hours);
    static M_BYTES sealed;
    M_Seal(&chunks, &sealed);
    *size = (size_t)sealed.size;
    return Mem_Dup(sealed.data, *size);
}

static void M_SetUp(const char *const user_dir)
{
    Random_Seed(0x1234);
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, user_dir)));
    Saves_Load();
    M_LoadRecords(Saves_GetScoreFile());
    if (m_PlayStats.header.magic == 0) {
        m_PlayStats.header.magic = 0x54534c50;
        m_PlayStats.header.size = M_PLAY_STATS_SIZE;
        m_PlayStats.header.version = 3;
    }
}

// Saves m_Lists, m_LastName and m_PlayStats into score.dat.
static void M_Put(void)
{
    const SAVES_PROGRESS progress = {
        .last_name = &m_LastName,
        .play_stats = &m_PlayStats,
    };
    Saves_PutHighScoreLists(m_Lists, &progress);
}

static void M_TearDown(void)
{
    Saves_Free();
    ReplayFiles_Clear();
    NullHost_CloseFiles();
}

TEST(open_reads_the_records_of_the_score_file)
{
    char *const directory = TestDir_Prepare("open");
    char *const path = TestDir_Join(directory, "score.dat");
    size_t size = 0;
    uint8_t *const data = M_ScoreBytes(11, &size);
    TestDir_Write(path, data, size);
    Mem_Free(data);
    M_SetUp(directory);
    CHECK_EQ_INT(m_Lists[2][2].entries[0].score, 4000000);
    CHECK_EQ_INT(m_PlayStats.play_hours, 11);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(open_treats_an_invalid_score_file_as_empty)
{
    char *const directory = TestDir_Prepare("invalid");
    char *const path = TestDir_Join(directory, "score.dat");
    TestDir_Write(path, "not a score file at all, too short?", 36);
    M_SetUp(directory);
    CHECK(Saves_GetScoreFile()->data == nullptr);
    CHECK_EQ_INT(m_Lists[0][0].entries[0].score, SCORE_DEFAULT_HIGH_SCORE);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(save_draws_the_chunk_order_then_the_key_and_random_byte)
{
    M_SetUp(nullptr);
    RANDOM_STATE expected = *g_Random;
    SAVES_CHUNK order[SAVES_CHUNK_COUNT] = {};
    uint32_t left = 7;
    int32_t placed = 0;
    while (left != 0) {
        const uint32_t chunk = RandomReference_U32InRange(&expected, 3);
        if ((left & 1u << chunk) != 0) {
            order[placed++] = (SAVES_CHUNK)chunk;
            left &= ~(1u << chunk);
        }
    }
    const uint8_t key = (uint8_t)RandomReference_U16InRange(&expected, 256);
    const uint8_t random = (uint8_t)RandomReference_U16InRange(&expected, 256);
    M_Put();
    CHECK(memcmp(g_Random, &expected, sizeof(expected)) == 0);
    const SCORE_FILE *const file = Saves_GetScoreFile();
    CHECK_EQ_INT(file->data[1], key);
    CHECK_EQ_INT(file->data[6], random);
    const uint32_t magics[] = { HIGH_SCORE_MAGIC, 0x4d4e534c, 0x54534c50 };
    const int32_t sizes[] = { M_HIGH_SCORES_SIZE, 0x18, M_PLAY_STATS_SIZE };
    int32_t at = M_HEADER_SIZE + 12;
    for (int32_t i = 0; i < SAVES_CHUNK_COUNT; i++) {
        CHECK_EQ_INT(M_Get32(file->data, at), magics[order[i]]);
        at += sizes[order[i]];
    }
    M_TearDown();
}

TEST(a_saved_score_file_is_written_after_the_tick)
{
    char *const directory = TestDir_Prepare("write");
    char *const path = TestDir_Join(directory, "score.dat");
    M_SetUp(directory);
    m_PlayStats.play_hours = 3;
    M_Put();
    CHECK(!File_Exists(path));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(File_Exists(path));
    M_TearDown();
    M_SetUp(directory);
    CHECK_EQ_INT(m_PlayStats.play_hours, 3);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(saves_without_a_user_directory_stay_in_memory_and_fail_to_write)
{
    M_SetUp(nullptr);
    M_Put();
    const RESULT result = Saves_Write();
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK(Saves_GetScoreFile()->data != nullptr);
    M_TearDown();
}

// Returns a replay whose round 2 has P1 play character.
static uint8_t *M_ReplayBytes(const uint8_t character, size_t *const size)
{
    REPLAY_FRAME frames[3] = {};
    uint8_t fps[] = { 60 };
    REPLAY_ROUND round = { .fps = fps, .fps_count = 1 };
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        round.streams[side].frames = frames;
        round.streams[side].frame_count = 3;
    }
    round.streams[SIDE_P1].character = character;
    const REPLAY_FILE file = {
        .saved = 1,
        .difficulty = 1,
        .mode = 2,
        .date = "11/16",
        .name = "TEST",
        .random = { 70, 1, 2 },
        .version_letter = 'a',
        .sub_version = 0x150,
        .format_version = 30,
        .rounds = { [2] = &round },
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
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

TEST(put_replay_file_replaces_a_listed_replay_and_writes_it)
{
    char *const directory = TestDir_Prepare("resave");
    char *const replay_dir = TestDir_Join(directory, "replay");
    char *const replay_path = TestDir_Join(replay_dir, "th9_03.rpy");
    CHECK(Result_Log(File_MakeDir(replay_dir), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const first = M_ReplayBytes(11, &size);
    M_Save(replay_path, first, size);
    M_SetUp(directory);
    static SAVED_REPLAY listed[SAVED_REPLAY_COUNT];
    CHECK_EQ_INT(Saves_ListReplays(listed), 1);
    char path[SAVED_REPLAY_PATH_SIZE];
    memcpy(path, listed[0].path, sizeof(path));
    CHECK_EQ_STR(path, "replay/th9_03.rpy");

    uint8_t *const data = M_ReplayBytes(12, &size);
    uint8_t *const copy = Mem_Dup(data, size);
    Saves_PutReplayFile(path, data, size);
    CHECK_EQ_INT(Saves_ListReplays(listed), 1);
    CHECK(listed[0].summary.rounds[2]);
    CHECK_EQ_INT(listed[0].summary.characters[2][0], 12);
    CHECK_EQ_STR(listed[0].label, "No.03");
    size_t kept_size = 0;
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

TEST(scan_lists_user_replays_after_the_slots)
{
    char *const directory = TestDir_Prepare("user_replays");
    char *const replay_dir = TestDir_Join(directory, "replay");
    CHECK(Result_Log(File_MakeDir(replay_dir), LOG_LEVEL_ERROR));
    const char *const names[] = {
        "TH9_UDabcd.rpy",
        "th9_25.rpy",
        "x.rpy",
        "th8_udabcd.rpy",
    };
    for (int32_t i = 0; i < 4; i++) {
        char *const path = TestDir_Join(replay_dir, names[i]);
        size_t size = 0;
        uint8_t *const data = M_ReplayBytes((uint8_t)i, &size);
        M_Save(path, data, size);
        Mem_Free(path);
    }
    M_SetUp(directory);
    static SAVED_REPLAY listed[SAVED_REPLAY_COUNT];
    CHECK_EQ_INT(Saves_ListReplays(listed), 2);
    CHECK_EQ_STR(listed[0].label, "No.25");
    CHECK_EQ_STR(listed[1].label, "abcd");
    CHECK_EQ_STR(listed[1].path, "replay/TH9_UDabcd.rpy");
    M_TearDown();
    Mem_Free(replay_dir);
    Mem_Free(directory);
}

TEST(put_replay_file_fills_an_empty_slot)
{
    char *const directory = TestDir_Prepare("new_slot");
    M_SetUp(directory);
    char *const path = Saves_GetSlotPath(4);
    CHECK_EQ_STR(path, "replay/th9_05.rpy");
    CHECK(!Saves_GetSlot(4)->valid);
    size_t size = 0;
    uint8_t *const data = M_ReplayBytes(7, &size);
    Saves_PutReplayFile(path, data, size);
    const SAVED_REPLAY *const slot = Saves_GetSlot(4);
    CHECK(slot->valid);
    CHECK_EQ_STR(slot->label, "No.05");
    CHECK_EQ_INT(slot->summary.characters[2][0], 7);
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    char *const disk_path = TestDir_Join(directory, path);
    CHECK(File_Exists(disk_path));
    Mem_Free(disk_path);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}
