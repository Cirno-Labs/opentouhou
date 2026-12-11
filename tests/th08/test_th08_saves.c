#include "tests/host_fake.h"
#include "tests/random_reference.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "th08/progress.h"
#include "th08/replay.h"
#include "th08/saves.h"
#include "th08/session.h"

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

#define M_HEADER_SIZE 0x1c
#define M_EXE_SIZE 840704
#define M_EXE_CHECKSUM 0xa26861b9

typedef struct {
    uint8_t data[0x8000];
    int32_t size;
} M_BYTES;

static const CRYPT_KEY m_ScoreKey = { 0x59, 0x79, 0x100, 0xc00 };

static SPELL_CARD_HISTORY m_Cards[SPELL_CARD_COUNT];
static CLEARS m_Clears[SCORE_SHOT_SLOT_COUNT];
static PRACTICE_SCORES m_Practice[SCORE_SHOT_COUNT];
static HIGH_SCORE_LIST m_Lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
static LAST_NAME m_LastName;
static LAST_SPELLS m_LastSpells;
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
    M_PutChunkHeader(bytes, "TH8K", 12, 1);
}

// Puts a high score with every field set, as the original writes it.
static void M_PutHighScore(
    M_BYTES *const bytes, const uint32_t score, const int32_t shot,
    const int32_t difficulty, const uint32_t version)
{
    const int32_t start = bytes->size;
    M_PutChunkHeader(bytes, "HSCR", 0x168, version);
    bytes->data[start + 9] = 0;
    bytes->data[start + 10] = 0x0a;
    bytes->data[start + 11] = 0x0b;
    M_Put32(bytes, score);
    M_Put32(bytes, 0x3f800000); // 1.0f
    M_Put8(bytes, (uint32_t)shot);
    M_Put8(bytes, (uint32_t)difficulty);
    M_Put8(bytes, 3);
    M_PutText(bytes, "ABCDEFGH");
    M_PutText(bytes, "11/16");
    M_Put8(bytes, 2);
    M_Put8(bytes, 0x27);
    M_PutPattern(bytes, 0x168 - 0x28 - 2, score);
    M_Put8(bytes, 0);
    M_Put8(bytes, 0x67);
}

static void M_PutSpellCard(M_BYTES *const bytes, const int32_t index)
{
    M_PutChunkHeader(bytes, "CATK", 0x22c, 3);
    M_Put16(bytes, (uint32_t)index);
    M_Put8(bytes, 0x42);
    M_Put8(bytes, 2);
    M_PutPattern(bytes, 0x22c - 0x10, (uint32_t)index);
}

static void M_PutClear(M_BYTES *const bytes, const int32_t shot)
{
    M_PutChunkHeader(bytes, "CLRD", 0x24, 4);
    for (int32_t i = 0; i < 10; i++) {
        M_Put16(bytes, (uint32_t)(0x100 * shot + i));
    }
    M_Put8(bytes, 1);
    M_Put8(bytes, (uint32_t)shot);
    M_PutPattern(bytes, 2, 0x22);
}

static void M_PutPractice(M_BYTES *const bytes, const int32_t shot)
{
    M_PutChunkHeader(bytes, "PSCR", 0x178, 2);
    for (int32_t i = 0; i < 90; i++) {
        M_Put32(bytes, (uint32_t)(1000 * shot + i));
    }
    M_Put8(bytes, (uint32_t)shot);
    M_Put8(bytes, 1);
    M_PutPattern(bytes, 2, 0x76);
}

static void M_PutPlayStats(M_BYTES *const bytes, const uint32_t hours)
{
    M_PutChunkHeader(bytes, "PLST", 0x228, 2);
    M_PutPattern(bytes, 16, 1);
    M_Put32(bytes, hours);
    M_PutPattern(bytes, 0x228 - 12 - 20, hours);
}

static void M_PutLastName(M_BYTES *const bytes, const char letter)
{
    M_PutChunkHeader(bytes, "LSNM", 0x18, 1);
    for (int32_t i = 0; i < 12; i++) {
        M_Put8(bytes, (uint8_t)letter);
    }
}

static void M_PutLastSpells(M_BYTES *const bytes, const uint32_t first)
{
    M_PutChunkHeader(bytes, "FLSP", 0x20, 1);
    M_Put8(bytes, first);
    M_PutPattern(bytes, 0x13, 0);
}

static void M_PutVersion(M_BYTES *const bytes)
{
    M_PutChunkHeader(bytes, "VRSM", 0x1c, 1);
    M_PutText(bytes, "0100d");
    M_Put16(bytes, 0);
    M_Put32(bytes, M_EXE_SIZE);
    M_Put32(bytes, M_EXE_CHECKSUM);
}

// Puts every chunk in the order and form that SaveScoreDat writes them.
static void M_PutEveryChunk(M_BYTES *const bytes)
{
    M_Start(bytes);
    M_PutHighScore(bytes, 5000000, 3, 1, 4);
    M_PutHighScore(bytes, 7000000, 11, 4, 4);
    for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
        M_PutClear(bytes, shot);
    }
    M_PutSpellCard(bytes, 5);
    M_PutSpellCard(bytes, 0xdd);
    M_PutPractice(bytes, 2);
    M_PutPractice(bytes, 11);
    M_PutLastName(bytes, 'N');
    M_PutLastSpells(bytes, 0xcd);
    M_PutPlayStats(bytes, 7);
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
    size_t packed;
    uint8_t *const body = M_TakeBuffer(&writer, &packed);
    uint8_t data[sizeof(out->data)] = {};
    memcpy(data + M_HEADER_SIZE, body, packed);
    Allocator_Free(&g_HeapAllocator, body, packed);
    const int32_t size = M_HEADER_SIZE + (int32_t)packed;
    data[0] = 0x77;
    data[1] = 0x5a;
    data[4] = version;
    data[6] = 0x3e;
    data[7] = 0x88;
    data[8] = M_HEADER_SIZE;
    data[0xc] = 0x99;
    data[0xf] = 0xaa;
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
    M_SealWith(chunks, 1, true, out);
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
    M_BYTES sealed;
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
    M_BYTES sealed;
    M_Seal(chunks, &sealed);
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
            Saves_ResetHighScores(&m_Lists[d][s], d);
        }
    }
    Saves_LoadLastName(&empty, &m_LastName);
    memset(&m_LastSpells, 0, sizeof(m_LastSpells));
    memset(&m_PlayStats, 0, sizeof(m_PlayStats));
    m_PlayStats.header = (CHUNK_HEADER) {
        .magic = 0x54534c50,
        .size = 0x228,
        .size2 = 0x228,
        .version = 2,
    };
}

// Loads every record of file into the records, as the game does.
static void M_LoadRecords(const SCORE_FILE *const file)
{
    M_ResetRecords();
    Saves_LoadHighScoreLists(file, m_Lists);
    Saves_LoadSpellCards(file, m_Cards);
    Saves_LoadClears(file, m_Clears);
    Saves_LoadPractice(file, m_Practice);
    Saves_LoadLastName(file, &m_LastName);
    Saves_LoadLastSpells(file, &m_LastSpells);
    Saves_LoadPlayStats(file, &m_PlayStats);
}

static uint8_t *M_Write(
    const SCORE_FILE *const previous, const uint8_t key, const uint8_t random,
    size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const SAVES_PROGRESS progress = {
        .spell_cards = m_Cards,
        .clears = m_Clears,
        .practice = m_Practice,
        .last_name = &m_LastName,
        .last_spells = &m_LastSpells,
        .play_stats = &m_PlayStats,
    };
    Saves_WriteScoreFile(&writer, previous, m_Lists, &progress, key, random);
    return M_TakeBuffer(&writer, size);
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

TEST(read_unpacks_a_file_with_every_chunk)
{
    M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    SCORE_FILE file = M_Read(&chunks);
    CHECK_EQ_INT(file.size, M_HEADER_SIZE + chunks.size);
    CHECK(memcmp(file.data + M_HEADER_SIZE, chunks.data, chunks.size) == 0);
    M_LoadRecords(&file);
    const HIGH_SCORE *const entry = &m_Lists[1][3].entries[0];
    CHECK_EQ_INT(entry->magic, HIGH_SCORE_MAGIC);
    CHECK_EQ_INT(entry->score, 5000000);
    CHECK(entry->slowdown == 1.0f);
    CHECK_EQ_INT(entry->stage, 3);
    CHECK_EQ_STR((const char *)entry->name, "ABCDEFGH");
    CHECK_EQ_STR(entry->date, "11/16");
    CHECK_EQ_INT(entry->continues_used, 2);
    CHECK_EQ_INT(entry->reserved_27, 0x27);
    CHECK_EQ_INT(entry->reserved_167, 0x67);
    CHECK_EQ_INT(m_Lists[4][11].entries[0].score, 7000000);
    CHECK_EQ_INT(m_Lists[1][3].entries[1].magic, HIGH_SCORE_DEFAULT_MAGIC);
    CHECK_EQ_INT(m_Cards[0xdd].index, 0xdd);
    CHECK_EQ_INT(m_Cards[0xdd].difficulty, 2);
    CHECK_EQ_INT(m_Cards[4].header.magic, 0);
    CHECK_EQ_INT(m_Clears[12].no_continues[0], 0xc00);
    CHECK_EQ_INT(m_Clears[12].with_continues[4], 0xc09);
    CHECK_EQ_INT(m_Clears[12].can_skip_ending, 1);
    CHECK_EQ_INT(m_Practice[11].play_count[0][0], 11000);
    CHECK_EQ_INT(m_Practice[11].scores[8][4], 11089);
    CHECK_EQ_INT(m_Practice[0].practised, 0);
    CHECK_EQ_INT(m_LastName.name[11], 'N');
    CHECK_EQ_INT(m_LastSpells.open[0], 0xcd);
    CHECK_EQ_INT(m_PlayStats.play_hours, 7);
    Saves_FreeScoreFile(&file);
}

TEST(a_file_read_and_written_again_is_byte_identical)
{
    M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    M_BYTES sealed;
    M_Seal(&chunks, &sealed);
    SCORE_FILE file = M_ReadBytes(sealed.data, (size_t)sealed.size);
    M_LoadRecords(&file);
    size_t size;
    uint8_t *const data = M_Write(&file, file.data[1], file.data[6], &size);
    CHECK_EQ_INT(size, sealed.size);
    CHECK(memcmp(data, sealed.data, size) == 0);
    Allocator_Free(&g_HeapAllocator, data, size);
    Saves_FreeScoreFile(&file);
}

TEST(the_block_cipher_wraps_the_file_both_ways)
{
    M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    M_BYTES plain;
    M_SealWith(&chunks, 1, false, &plain);
    CHECK(M_ReadFails(&plain));

    M_ResetRecords();
    const SCORE_FILE previous = {};
    size_t size;
    uint8_t *const data = M_Write(&previous, 0x5a, 0x3e, &size);
    uint8_t *const opened = Mem_Alloc(size);
    Crypt_Decrypt(data, size, &m_ScoreKey, opened);
    CHECK_EQ_INT(opened[1], 0x5a);
    uint8_t key = 0;
    for (size_t i = 2; i < size; i++) {
        key = (uint8_t)(key + opened[i - 1]);
        key = (uint8_t)(((key & 0xe0) >> 5) | ((key & 0x1f) << 3));
        opened[i] ^= key;
    }
    CHECK_EQ_INT(M_Get16(opened, 4), 1);
    CHECK_EQ_INT(opened[6], 0x3e);
    CHECK_EQ_INT(M_Get32(opened, 8), M_HEADER_SIZE);
    CHECK_EQ_INT(M_Get32(opened, 0x18), size - M_HEADER_SIZE);
    Mem_Free(opened);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(read_rejects_a_short_or_truncated_file)
{
    M_BYTES bytes = { .size = M_HEADER_SIZE - 1 };
    CHECK(M_ReadFails(&bytes));
    M_BYTES chunks;
    M_PutEveryChunk(&chunks);
    M_Seal(&chunks, &bytes);
    bytes.size -= 40;
    CHECK(M_ReadFails(&bytes));
}

TEST(read_rejects_a_wrong_checksum)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_BYTES sealed;
    M_SealWith(&chunks, 1, false, &sealed);
    sealed.data[sealed.size - 1] ^= 1;
    M_BYTES outer = { .size = sealed.size };
    Crypt_Encrypt(sealed.data, (size_t)sealed.size, &m_ScoreKey, outer.data);
    CHECK(M_ReadFails(&outer));
}

TEST(read_rejects_the_file_version_of_another_game)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_BYTES sealed;
    M_SealWith(&chunks, 0xb, true, &sealed);
    CHECK(M_ReadFails(&sealed));
}

TEST(read_rejects_a_file_without_a_version_1_th8k)
{
    M_BYTES chunks = {};
    M_PutClear(&chunks, 0);
    CHECK(M_ChunksFail(&chunks));
    M_Start(&chunks);
    M_PutChunkHeader(&chunks, "TH8K", 12, 2);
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

TEST(load_skips_the_chunk_versions_of_other_games)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutHighScore(&chunks, 7000000, 0, 0, 1);
    M_PutChunkHeader(&chunks, "CATK", 0x22c, 1);
    M_PutPattern(&chunks, 0x22c - 12, 0);
    SCORE_FILE file = M_Read(&chunks);
    uint8_t continues = 9;
    CHECK_EQ_INT(Saves_GetHighScore(&file, 0, 0, &continues), 100000);
    CHECK_EQ_INT(continues, 0);
    memset(m_Cards, 0, sizeof(m_Cards));
    Saves_LoadSpellCards(&file, m_Cards);
    CHECK_EQ_INT(m_Cards[0].header.magic, 0);
    Saves_FreeScoreFile(&file);
}

TEST(defaults_count_down_from_100000_at_stage_1)
{
    HIGH_SCORE_LIST list;
    Saves_ResetHighScores(&list, 3);
    CHECK_EQ_INT(list.count, 10);
    CHECK_EQ_INT(list.entries[0].score, 100000);
    CHECK_EQ_INT(list.entries[9].score, 10000);
    CHECK_EQ_INT(list.entries[9].difficulty, 3);
    CHECK_EQ_INT(list.entries[9].stage, 0);
    CHECK_EQ_INT(list.entries[9].is_default, 1);
    CHECK_EQ_INT(list.entries[9].magic, HIGH_SCORE_DEFAULT_MAGIC);
    CHECK_EQ_STR((const char *)list.entries[0].name, "--------");
    CHECK_EQ_STR(list.entries[0].date, "--/--");
}

TEST(insert_places_a_tie_first)
{
    HIGH_SCORE_LIST list;
    Saves_ResetHighScores(&list, 0);
    const HIGH_SCORE entry = { .magic = HIGH_SCORE_MAGIC, .score = 50000 };
    CHECK_EQ_INT(Saves_InsertHighScore(&list, &entry), 5);
    CHECK_EQ_INT(list.entries[5].magic, HIGH_SCORE_MAGIC);
    CHECK_EQ_INT(list.entries[6].score, 50000);
    CHECK_EQ_INT(list.entries[9].score, 20000);
    const HIGH_SCORE low = { .magic = HIGH_SCORE_MAGIC, .score = 1 };
    CHECK_EQ_INT(Saves_InsertHighScore(&list, &low), HIGH_SCORE_LIST_SIZE);
    CHECK_EQ_INT(list.entries[9].score, 20000);
}

TEST(high_score_has_a_floor_of_100000_and_takes_the_best_continues)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutHighScore(&chunks, 90000, 4, 1, 4);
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
    M_PutSpellCard(&chunks, 0xdd);
    M_PutSpellCard(&chunks, 0xde);
    M_PutSpellCard(&chunks, 3);
    SCORE_FILE file = M_Read(&chunks);
    memset(m_Cards, 0, sizeof(m_Cards));
    m_Cards[3].attempts[0] = 77;
    Saves_LoadSpellCards(&file, m_Cards);
    const SPELL_CARD_HISTORY *const card = &m_Cards[0xdd];
    CHECK_EQ_INT(card->header.magic, SPELL_CARD_MAGIC);
    CHECK_EQ_INT(card->checksum, 0x42);
    CHECK_EQ_INT(card->name[0], 0xdd);
    CHECK_EQ_INT(card->reserved[3], (uint8_t)(0xdd + 0x22c - 0x10 - 1));
    CHECK_EQ_INT(m_Cards[3].attempts[0], 77);
    Saves_FreeScoreFile(&file);
}

TEST(clears_default_to_stage_one_and_stop_at_a_bad_shot)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutClear(&chunks, 12);
    M_PutClear(&chunks, 13);
    M_PutClear(&chunks, 0);
    SCORE_FILE file = M_Read(&chunks);
    Saves_LoadClears(&file, m_Clears);
    CHECK_EQ_INT(m_Clears[12].no_continues[0], 0xc00);
    CHECK_EQ_INT(m_Clears[0].no_continues[0], 1);
    CHECK_EQ_INT(m_Clears[0].with_continues[4], 1);
    CHECK_EQ_INT(m_Clears[0].header.magic, 0x44524c43);
    CHECK_EQ_INT(m_Clears[0].header.size, 0x24);
    CHECK_EQ_INT(m_Clears[0].header.version, 4);
    CHECK_EQ_INT(m_Clears[5].shot, 5);
    Saves_FreeScoreFile(&file);
}

TEST(practice_scores_default_to_zero_and_stop_at_a_bad_shot)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutPractice(&chunks, 1);
    M_PutPractice(&chunks, 12);
    M_PutPractice(&chunks, 0);
    SCORE_FILE file = M_Read(&chunks);
    Saves_LoadPractice(&file, m_Practice);
    CHECK_EQ_INT(m_Practice[1].scores[0][0], 1045);
    CHECK_EQ_INT(m_Practice[1].practised, 1);
    CHECK_EQ_INT(m_Practice[0].scores[0][0], 0);
    CHECK_EQ_INT(m_Practice[0].practised, 0);
    CHECK_EQ_INT(m_Practice[0].header.version, 2);
    CHECK_EQ_INT(m_Practice[0].header.size, 0x178);
    CHECK_EQ_INT(m_Practice[7].shot, 7);
    Saves_FreeScoreFile(&file);
}

TEST(play_stats_take_the_last_record_and_names_the_first)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutPlayStats(&chunks, 3);
    M_PutLastName(&chunks, 'A');
    M_PutLastSpells(&chunks, 0xcd);
    M_PutLastName(&chunks, 'B');
    M_PutLastSpells(&chunks, 0);
    M_PutPlayStats(&chunks, 8);
    SCORE_FILE file = M_Read(&chunks);
    PLAY_STATS stats = {};
    Saves_LoadPlayStats(&file, &stats);
    CHECK_EQ_INT(stats.play_hours, 8);
    LAST_NAME name = {};
    CHECK(Saves_LoadLastName(&file, &name));
    CHECK_EQ_INT(name.name[11], 'A');
    LAST_SPELLS last_spells = {};
    CHECK(Saves_LoadLastSpells(&file, &last_spells));
    CHECK_EQ_INT(last_spells.open[0], 0xcd);
    Saves_FreeScoreFile(&file);
    const SCORE_FILE empty = {};
    stats.play_hours = 9;
    Saves_LoadPlayStats(&empty, &stats);
    CHECK_EQ_INT(stats.play_hours, 9);
    CHECK(!Saves_LoadLastName(&empty, &name));
    CHECK_EQ_STR((const char *)name.name, "        ");
    CHECK(!Saves_LoadLastSpells(&empty, &last_spells));
    CHECK_EQ_INT(last_spells.open[0], 0xcd);
}

TEST(load_stops_at_a_record_past_the_data)
{
    M_BYTES chunks;
    M_Start(&chunks);
    M_PutClear(&chunks, 1);
    M_PutChunkHeader(&chunks, "CLRD", 12, 4);
    SCORE_FILE file = M_Read(&chunks);
    Saves_LoadClears(&file, m_Clears);
    CHECK_EQ_INT(m_Clears[1].no_continues[0], 0x100);
    Saves_FreeScoreFile(&file);
}

TEST(write_keeps_the_header_bytes_of_the_previous_file)
{
    M_ResetRecords();
    uint8_t previous_bytes[M_HEADER_SIZE] = { 0x71 };
    previous_bytes[7] = 0x87;
    previous_bytes[0xc] = 0x9c;
    previous_bytes[0xf] = 0xaf;
    const SCORE_FILE previous = { previous_bytes, M_HEADER_SIZE };
    size_t size;
    uint8_t *const data = M_Write(&previous, 0x9c, 0x3e, &size);
    SCORE_FILE file = M_ReadBytes(data, size);
    const uint8_t *const header = file.data;
    CHECK_EQ_INT(header[0], 0x71);
    CHECK_EQ_INT(header[1], 0x9c);
    CHECK_EQ_INT(M_Get16(header, 4), 1);
    CHECK_EQ_INT(header[6], 0x3e);
    CHECK_EQ_INT(header[7], 0x87);
    CHECK_EQ_INT(M_Get32(header, 0xc), 0xaf00009c);
    CHECK_EQ_INT(M_Get32(header, 0x10), file.size);
    CHECK_EQ_INT(M_Get32(header, 0x14), file.size - M_HEADER_SIZE);
    Saves_FreeScoreFile(&file);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(write_lays_out_every_chunk_in_order)
{
    M_ResetRecords();
    m_Cards[7].header.magic = SPELL_CARD_MAGIC;
    m_Cards[7].index = 99;
    m_Practice[2].practised = 1;
    SCORE_FILE file = M_WriteAndRead();
    const uint8_t *chunk = file.data + M_HEADER_SIZE;
    const char *const order[] = {
        "TH8K", "CATK", "PSCR", "LSNM", "FLSP", "PLST", "VRSM",
    };
    const uint32_t sizes[] = { 12, 0x22c, 0x178, 0x18, 0x20, 0x228, 0x1c };
    const uint32_t versions[] = { 1, 3, 2, 1, 1, 2, 1 };
    for (int32_t i = 0; i < 7; i++) {
        CHECK(memcmp(chunk, order[i], 4) == 0);
        CHECK_EQ_INT(M_Get16(chunk, 4), sizes[i]);
        CHECK_EQ_INT(M_Get16(chunk, 6), sizes[i]);
        CHECK_EQ_INT(chunk[8], versions[i]);
        chunk += sizes[i];
        // The clears of every shot and the total follow TH8K.
        for (int32_t k = 0; i == 0 && k < SCORE_SHOT_SLOT_COUNT; k++) {
            CHECK(memcmp(chunk, "CLRD", 4) == 0);
            CHECK_EQ_INT(chunk[8], 4);
            CHECK_EQ_INT(chunk[0x21], k);
            chunk += 0x24;
        }
    }
    CHECK(chunk == file.data + file.size);
    const uint8_t *const card = chunk - 0x1c - 0x228 - 0x20 - 0x18 - 0x178;
    CHECK_EQ_INT(M_Get16(card - 0x22c, 12), 7);
    const uint8_t *const version = chunk - 0x1c;
    CHECK(memcmp(version + 12, "0100d", 6) == 0);
    CHECK_EQ_INT(M_Get32(version, 20), M_EXE_SIZE);
    CHECK_EQ_INT(M_Get32(version, 24), M_EXE_CHECKSUM);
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
    Saves_InsertHighScore(&m_Lists[3][2], &entry);
    entry.score = 5000;
    Saves_InsertHighScore(&m_Lists[3][2], &entry);
    SCORE_FILE file = M_WriteAndRead();
    const uint8_t *const chunk = file.data + M_HEADER_SIZE + 12;
    CHECK(memcmp(chunk, "HSCR", 4) == 0);
    CHECK_EQ_INT(chunk[8], 4);
    CHECK_EQ_INT(chunk[9], 0);
    CHECK(memcmp(chunk + 0x168, "CLRD", 4) == 0);
    HIGH_SCORE_LIST list = {};
    Saves_LoadHighScores(&file, &list, 2, 3);
    CHECK_EQ_INT(list.count, 1);
    CHECK_EQ_INT(list.entries[0].score, 85000);
    CHECK_EQ_INT(list.entries[0].stage, 99);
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
        .reserved_27 = 7,
        .play_frames = 54321,
        .point_items = 1200,
        .reserved_6c = { 3, 4, 5, 6 },
        .misses = 2,
        .bombs = 3,
        .last_spells = 4,
        .pauses = 5,
        .time_orbs = 6789,
        .human_rate = 5050,
        .is_default = 0,
        .reserved_167 = 9,
    };
    memcpy(entry.name, "ROUND   ", 9);
    memcpy(entry.date, "02/29", 6);
    entry.config[0x1c] = 2;
    entry.spell_cards[0xdd] = 1;
    Saves_InsertHighScore(&m_Lists[4][11], &entry);
    m_Clears[3].no_continues[4] = CLEAR_FINAL_A;
    m_Clears[12].with_continues[1] = 0x1ff;
    m_Clears[3].reserved[1] = 0x55;
    m_Practice[3].scores[8][4] = 4242;
    m_Practice[3].play_count[2][1] = 17;
    m_Practice[3].practised = 1;
    SPELL_CARD_HISTORY *const card = &m_Cards[0xdd];
    card->header.magic = SPELL_CARD_MAGIC;
    card->header.reserved[2] = 0x66;
    card->checksum = 0x99;
    card->difficulty = 4;
    memcpy(card->name, "Last\0\x12", 6);
    card->comment[47] = 0x31;
    card->note2[63] = 0x32;
    card->max_bonus[12] = 123456;
    card->practice_attempts[11] = 12;
    card->practice_captures[0] = 9;
    card->reserved[3] = 0x77;
    m_LastName.name[0] = 'Z';
    m_LastSpells.open[19] = 0xe0;
    m_PlayStats.run_milliseconds = 999;
    m_PlayStats.counts[6].practices = 31;
    m_PlayStats.counts[2].plays[12] = 8;
    m_PlayStats.bgm_heard[0x1f] = 1;
    SCORE_FILE file = M_WriteAndRead();

    HIGH_SCORE_LIST list;
    Saves_ResetHighScores(&list, 4);
    Saves_LoadHighScores(&file, &list, 11, 4);
    HIGH_SCORE expected = entry;
    expected.difficulty = 4;
    expected.shot = 11;
    CHECK(memcmp(&list.entries[0], &expected, sizeof(expected)) == 0);
    CHECK_EQ_INT(list.entries[1].magic, HIGH_SCORE_DEFAULT_MAGIC);
    CLEARS clears[SCORE_SHOT_SLOT_COUNT];
    Saves_LoadClears(&file, clears);
    CHECK(memcmp(clears, m_Clears, sizeof(clears)) == 0);
    static PRACTICE_SCORES practice[SCORE_SHOT_COUNT];
    Saves_LoadPractice(&file, practice);
    CHECK(memcmp(practice, m_Practice, sizeof(practice)) == 0);
    static SPELL_CARD_HISTORY cards[SPELL_CARD_COUNT];
    memset(cards, 0, sizeof(cards));
    Saves_LoadSpellCards(&file, cards);
    SPELL_CARD_HISTORY expected_card = *card;
    expected_card.header.size = 0x22c;
    expected_card.header.size2 = 0x22c;
    expected_card.header.version = 3;
    expected_card.index = 0xdd;
    CHECK(memcmp(&cards[0xdd], &expected_card, sizeof(expected_card)) == 0);
    CHECK_EQ_INT(cards[0xdc].header.magic, 0);
    LAST_NAME name;
    CHECK(Saves_LoadLastName(&file, &name));
    CHECK(memcmp(&name, &m_LastName, sizeof(name)) == 0);
    LAST_SPELLS last_spells = {};
    CHECK(Saves_LoadLastSpells(&file, &last_spells));
    CHECK_EQ_INT(last_spells.header.magic, 0x50534c46);
    CHECK_EQ_INT(last_spells.header.size, 0x20);
    CHECK_EQ_INT(last_spells.header.version, 1);
    CHECK(memcmp(last_spells.open, m_LastSpells.open, 0x14) == 0);
    PLAY_STATS stats;
    Saves_LoadPlayStats(&file, &stats);
    CHECK(memcmp(&stats, &m_PlayStats, sizeof(stats)) == 0);
    Saves_FreeScoreFile(&file);
}

// Returns a score file whose list of shot 2 on Hard holds score, and whose
// clears of shot 1 show stage 4 cleared.
static uint8_t *M_ScoreBytes(const uint32_t score, size_t *const size)
{
    M_ResetRecords();
    m_Clears[1].with_continues[2] = 1 << STAGE_4A;
    m_PlayStats.play_hours = 11;
    const HIGH_SCORE entry = {
        .magic = HIGH_SCORE_MAGIC,
        .score = score,
        .continues_used = 3,
    };
    Saves_InsertHighScore(&m_Lists[2][2], &entry);
    const SCORE_FILE empty = {};
    return M_Write(&empty, 0x21, 0x43, size);
}

static uint8_t *M_ReplayBytes(const uint32_t score, size_t *const size)
{
    REPLAY_FRAME frames[3] = {};
    REPLAY_STAGE stage = { .lives = 2, .frames = frames, .frame_count = 3 };
    uint8_t fps[] = { 60, 60 };
    const REPLAY_FILE file = {
        .saved = 1,
        .shot = 3,
        .difficulty = 1,
        .date = "11/16",
        .name = "TEST",
        .spell_card = -1,
        .score = score,
        .random = { 70, 1, 2 },
        .version_byte = 100,
        .sub_version = 0x100,
        .format_version = 30,
        .stages = { [1] = &stage },
        .fps = { [1] = fps },
        .fps_counts = { [1] = 2 },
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

static void M_SetUp(const char *const user_dir)
{
    Progress_Reset();
    Session_Reset();
    Session_SetCharacter(2);
    Session_SetDifficulty(2);
    Random_Seed(0x1234);
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, user_dir)));
    Saves_Load();
    Progress_LoadPlayStats();
}

static void M_TearDown(void)
{
    Saves_Free();
    ReplayFiles_Clear();
    NullHost_CloseFiles();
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

TEST(open_reads_the_game_records_of_the_score_file)
{
    char *const directory = M_OpenWithScore("open", 4000000);
    Progress_LoadGameProgress();
    CHECK_EQ_INT(g_Session->score.high, 4000000);
    CHECK_EQ_INT(g_Session->score.high_continues, 3);
    CHECK_EQ_INT(g_Progress->clears[1].with_continues[2], 1 << STAGE_4A);
    CHECK_EQ_INT(g_Progress->play_stats.play_hours, 11);
    M_TearDown();
    Mem_Free(directory);
}

TEST(open_treats_an_invalid_score_file_as_empty)
{
    char *const directory = TestDir_Prepare("invalid");
    char *const path = TestDir_Join(directory, "score.dat");
    TestDir_Write(path, "not a score file at all, too short?", 36);
    M_SetUp(directory);
    Progress_LoadGameProgress();
    CHECK_EQ_INT(g_Session->score.high, SCORE_DEFAULT_HIGH_SCORE);
    CHECK_EQ_INT(g_Progress->play_stats.header.size, 0x228);
    CHECK_EQ_INT(g_Progress->play_stats.header.version, 2);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(save_score_draws_the_key_and_random_byte)
{
    M_SetUp(nullptr);
    RANDOM_STATE expected = *g_Random;
    const uint8_t key = (uint8_t)RandomReference_U16InRange(&expected, 256);
    const uint8_t random = (uint8_t)RandomReference_U16InRange(&expected, 256);
    Progress_Save();
    CHECK(memcmp(g_Random, &expected, sizeof(expected)) == 0);
    const SCORE_FILE *const file = Saves_GetScoreFile();
    CHECK_EQ_INT(file->data[1], key);
    CHECK_EQ_INT(file->data[6], random);
    M_TearDown();
}

TEST(a_saved_score_file_is_written_after_the_tick)
{
    char *const directory = TestDir_Prepare("write");
    char *const path = TestDir_Join(directory, "score.dat");
    M_SetUp(directory);
    g_FakeHost.wall_clock = 0;
    Progress_StartPlayTime();
    g_FakeHost.wall_clock = 3 * 3600000;
    Progress_AddPlayTime();
    Progress_Save();
    CHECK(!File_Exists(path));
    CHECK(Result_Log(Saves_Write(), LOG_LEVEL_ERROR));
    CHECK(File_Exists(path));
    M_TearDown();
    M_SetUp(directory);
    CHECK_EQ_INT(g_Progress->play_stats.play_hours, 3);
    M_TearDown();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(saves_without_a_user_directory_stay_in_memory_and_fail_to_write)
{
    M_SetUp(nullptr);
    Progress_Save();
    const RESULT result = Saves_Write();
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK(Saves_GetScoreFile()->data != nullptr);
    M_TearDown();
}

TEST(put_replay_file_replaces_a_listed_replay_and_writes_it)
{
    char *const directory = TestDir_Prepare("resave");
    char *const replay_dir = TestDir_Join(directory, "replay");
    char *const replay_path = TestDir_Join(replay_dir, "th8_03.rpy");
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

TEST(scan_lists_user_replays_after_the_slots)
{
    char *const directory = TestDir_Prepare("user_replays");
    char *const replay_dir = TestDir_Join(directory, "replay");
    CHECK(Result_Log(File_MakeDir(replay_dir), LOG_LEVEL_ERROR));
    const char *const names[] = { "TH8_UDabcd.rpy", "th8_15.rpy", "x.rpy" };
    for (int32_t i = 0; i < 3; i++) {
        char *const path = TestDir_Join(replay_dir, names[i]);
        size_t size;
        uint8_t *const data = M_ReplayBytes((uint32_t)(10 + i), &size);
        M_Save(path, data, size);
        Mem_Free(path);
    }
    M_SetUp(directory);
    SAVED_REPLAY listed[SAVED_REPLAY_COUNT];
    CHECK_EQ_INT(Saves_ListReplays(listed), 2);
    CHECK_EQ_STR(listed[0].label, "No.15");
    CHECK_EQ_STR(listed[1].label, "User ");
    CHECK_EQ_STR(listed[1].path, "replay/TH8_UDabcd.rpy");
    M_TearDown();
    Mem_Free(replay_dir);
    Mem_Free(directory);
}

TEST(put_replay_file_fills_an_empty_slot)
{
    char *const directory = TestDir_Prepare("new_slot");
    M_SetUp(directory);
    char *const path = Saves_GetSlotPath(4);
    CHECK_EQ_STR(path, "replay/th8_05.rpy");
    CHECK(!Saves_GetSlot(4)->valid);
    size_t size;
    uint8_t *const data = M_ReplayBytes(333, &size);
    Saves_PutReplayFile(path, data, size);
    const SAVED_REPLAY *const slot = Saves_GetSlot(4);
    CHECK(slot->valid);
    CHECK_EQ_STR(slot->label, "No.05");
    CHECK_EQ_INT(slot->summary.score, 333);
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
    Session_SetPlaying(true);
    const float rates[] = { 60.0f, 50.0f, 40.0f, 20.0f };
    for (int32_t i = 0; i < 4; i++) {
        Saves_CountFrames(rates[i]);
    }
    const SAVES_CLOCK *const clock = Saves_GetClock();
    CHECK_EQ_STR(clock->date, "12/24");
    CHECK(clock->expected_frames == 240.0f);
    CHECK(clock->achieved_frames == 60.0f + 48.0f + 36.0f + 30.0f);
    M_TearDown();
}
