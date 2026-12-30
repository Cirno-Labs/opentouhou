#include "tests/test.h"
#include "tests/test_dir.h"
#include "th11/chain.h"
#include "th11/game.h"
#include "th11/progress.h"
#include "th11/random.h"
#include "th11/saves.h"

#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <string.h>

#define M_RECORD_SIZE 0x68d4
#define M_SETTINGS_SIZE 0x448
#define M_BODY_SIZE (7 * M_RECORD_SIZE + M_SETTINGS_SIZE)

static SCORE_FILE m_File;
static SCORE_FILE m_Read;
static uint8_t m_Body[M_BODY_SIZE];

static uint8_t *M_Write(size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(&writer, &m_File);
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    return data;
}

static RESULT M_ReadBytes(const uint8_t *const data, const size_t size)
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
    READER reader;
    Reader_OpenBuffer(&reader, data, 4, nullptr);
    const uint32_t value = Reader_ReadU32(&reader);
    Reader_Close(&reader);
    return value;
}

static void M_Decode(const uint8_t *const data, const size_t size)
{
    const size_t packed_size = size - 0x18;
    uint8_t *const packed = Mem_Alloc(packed_size);
    const CRYPT_KEY key = { 0xac, 0x35, 0x10, (int32_t)packed_size };
    Crypt_Decrypt(data + 0x18, packed_size, &key, packed);
    READER reader;
    Reader_OpenBuffer(&reader, packed, packed_size, nullptr);
    size_t decoded = 0;
    CHECK(Result_Ignore(
        Lzss_Decode(&reader, m_Body, sizeof(m_Body), &decoded, nullptr)));
    CHECK_EQ_INT(decoded, M_BODY_SIZE);
    Reader_Close(&reader);
    Mem_Free(packed);
}

static uint8_t *M_SealPacked(
    const uint8_t *const packed, const size_t packed_size,
    const size_t body_size, size_t *const size)
{
    uint8_t *const sealed = Mem_Alloc(packed_size);
    const CRYPT_KEY key = { 0xac, 0x35, 0x10, (int32_t)packed_size };
    Crypt_Encrypt(packed, packed_size, &key, sealed);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Writer_WriteU32(&writer, 0x31314854);
    Writer_WriteU32(&writer, (uint32_t)(packed_size + 0x18));
    Writer_WriteU16(&writer, 4);
    Writer_WriteU16(&writer, 0);
    Writer_WriteU32(&writer, 0x321);
    Writer_WriteU32(&writer, (uint32_t)packed_size);
    Writer_WriteU32(&writer, (uint32_t)body_size);
    Writer_WriteBytes(&writer, sealed, packed_size);
    Mem_Free(sealed);
    uint8_t *const data = Writer_TakeBuffer(&writer, size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    return data;
}

static uint8_t *M_Pack(const size_t body_size, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Lzss_Encode(m_Body, body_size, &writer);
    size_t packed_size = 0;
    uint8_t *const packed = Writer_TakeBuffer(&writer, &packed_size);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    uint8_t *const data = M_SealPacked(packed, packed_size, body_size, size);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    return data;
}

TEST(a_missing_final_zero_literal_is_rejected_even_when_its_checksum_matches)
{
    uint8_t settings[M_SETTINGS_SIZE] = { 0 };
    settings[0] = 'S';
    settings[1] = 'T';
    settings[4] = 0x4c;
    settings[5] = 1;
    settings[8] = 0x48;
    settings[9] = 4;
    memset(settings + 12, ' ', 8);
    uint8_t packed[M_SETTINGS_SIZE * 9 / 8] = { 0 };
    for (size_t i = 0; i < sizeof(settings); i++) {
        const uint32_t literal = 0x100u | settings[i];
        for (size_t bit = 0; bit < 9; bit++) {
            if ((literal & (1u << (8 - bit))) != 0) {
                const size_t position = i * 9 + bit;
                packed[position / 8] |= (uint8_t)(0x80u >> (position % 8));
            }
        }
    }
    size_t size = 0;
    uint8_t *data =
        M_SealPacked(packed, sizeof(packed), sizeof(settings), &size);
    CHECK(Result_Ignore(M_ReadBytes(data, size)));
    CHECK_EQ_INT(m_Read.flags, 0x321);
    Allocator_Free(&g_HeapAllocator, data, size);
    data = M_SealPacked(packed, sizeof(packed) - 1, sizeof(settings), &size);
    CHECK(!Result_Ignore(M_ReadBytes(data, size)));
    CHECK_EQ_INT(m_Read.flags, 0x100);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(defaults_match_the_compiled_spell_table_and_empty_names)
{
    Saves_ResetScoreFile(&m_File);
    CHECK_EQ_INT(m_File.flags, 0x100);
    CHECK_EQ_STR((const char *)m_File.settings.last_name, "        ");
    CHECK_EQ_INT(m_File.settings.random[511], 0);
    for (int32_t i = 0; i < 7; i++) {
        CHECK_EQ_INT(m_File.records[i].high_scores[4][0].score, 1000000);
        CHECK_EQ_INT(m_File.records[i].high_scores[0][9].score, 100000);
        CHECK_EQ_STR(
            (const char *)m_File.records[i].high_scores[0][0].name, "--------");
        CHECK_EQ_INT(m_File.records[i].spell_cards[174].index, 174);
        CHECK_EQ_INT(m_File.records[i].spell_cards[174].difficulty, 4);
    }
    CHECK_EQ_INT(Saves_CountSpellCards(0), 40);
    CHECK_EQ_INT(Saves_CountSpellCards(1), 40);
    CHECK_EQ_INT(Saves_CountSpellCards(2), 41);
    CHECK_EQ_INT(Saves_CountSpellCards(3), 41);
    CHECK_EQ_INT(Saves_CountSpellCards(4), 13);
    CHECK_EQ_INT(Saves_CountSpellCards(5), 0);
    CHECK_EQ_INT(Saves_GetSpellCardDifficulty(0), 2);
}

TEST(disk_offsets_and_checksums_match_cr_and_st_layouts)
{
    Saves_ResetScoreFile(&m_File);
    m_File.records[0].high_scores[0][0].date = INT64_C(0x123456789abcdef);
    m_File.records[0].high_scores[0][1].date = -INT64_C(0x123456789);
    m_File.records[0].play_count = 0x12345678;
    m_File.records[0].spell_cards[174].captures = 99999;
    m_File.settings.bad_endings[1][2] = 0x11;
    m_File.settings.cleared[0][1] = 0x10;
    m_File.settings.any_cleared = 0x11;
    m_File.settings.reserved_23[2] = 0x11;
    m_File.settings.random[511] = 0xbeef;
    size_t size = 0;
    uint8_t *const data = M_Write(&size);
    CHECK_EQ_INT(M_U32(data), 0x31314854);
    CHECK_EQ_INT(M_U32(data + 4), size);
    CHECK_EQ_INT(data[8], 4);
    CHECK_EQ_INT(M_U32(data + 20), M_BODY_SIZE);
    M_Decode(data, size);
    CHECK_EQ_INT(M_U32(m_Body), 0x5243);
    CHECK_EQ_INT(M_U32(m_Body + 8), 0x68d4);
    CHECK_EQ_INT(M_U32(m_Body + 0x20), 0x89abcdef);
    CHECK_EQ_INT(M_U32(m_Body + 0x24), 0x01234567);
    CHECK_EQ_INT(M_U32(m_Body + 0x588), 0x12345678);
    CHECK_EQ_INT(M_U32(m_Body + 0x664 + 174 * 0x90 + 0x80), 99999);
    for (int32_t shot = 0; shot < 7; shot++) {
        const uint8_t *const record = m_Body + shot * M_RECORD_SIZE;
        CHECK_EQ_INT(M_U32(record + 12), shot);
        uint32_t sum = 0;
        for (size_t i = 8; i < M_RECORD_SIZE; i++) {
            sum += record[i];
        }
        CHECK_EQ_INT(M_U32(record + 4), sum);
    }
    CHECK_EQ_INT(M_U32(m_Body + M_RECORD_SIZE + 4), 0xaf59);
    const uint8_t *const settings = m_Body + 7 * M_RECORD_SIZE;
    CHECK_EQ_INT(M_U32(settings), 0x5453);
    CHECK_EQ_INT(M_U32(settings + 8), 0x448);
    CHECK_EQ_INT(settings[0x1b], 0x11);
    CHECK_EQ_INT(settings[0x1d], 0x10);
    CHECK_EQ_INT(settings[0x22], 0x11);
    CHECK_EQ_INT(settings[0x25], 0x11);
    CHECK_EQ_INT(settings[0x444], 0xef);
    CHECK_EQ_INT(settings[0x445], 0xbe);
    uint32_t sum = 0;
    for (size_t i = 8; i < M_SETTINGS_SIZE; i++) {
        sum += settings[i];
    }
    CHECK_EQ_INT(M_U32(settings + 4), sum);
    CHECK(Result_Ignore(M_ReadBytes(data, size)));
    CHECK_EQ_INT(
        m_Read.records[0].high_scores[0][0].date, INT64_C(0x123456789abcdef));
    CHECK_EQ_INT(
        m_Read.records[0].high_scores[0][1].date, -INT64_C(0x123456789));
    CHECK_EQ_INT(m_Read.settings.cleared[0][1], 0x10);
    CHECK_EQ_INT(m_Read.settings.random[511], 0xbeef);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(bad_sections_leave_defaults_and_later_valid_sections_load)
{
    Saves_ResetScoreFile(&m_File);
    m_File.records[0].play_count = 7;
    m_File.records[1].play_count = 8;
    m_File.settings.cleared[1][2] = 0x11;
    size_t size = 0;
    uint8_t *data = M_Write(&size);
    M_Decode(data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    m_Body[4] ^= 1;
    m_Body[M_RECORD_SIZE + 2] = 1;
    data = M_Pack(sizeof(m_Body), &size);
    CHECK(Result_Ignore(M_ReadBytes(data, size)));
    CHECK_EQ_INT(m_Read.records[0].play_count, 0);
    CHECK_EQ_INT(m_Read.records[1].play_count, 0);
    CHECK_EQ_INT(m_Read.settings.cleared[1][2], 0x11);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(malformed_envelopes_fail_without_discarding_earlier_sections)
{
    Saves_ResetScoreFile(&m_File);
    m_File.records[0].play_count = 17;
    size_t size = 0;
    uint8_t *data = M_Write(&size);
    CHECK(!Result_Ignore(M_ReadBytes(data, 10)));
    CHECK(!Result_Ignore(M_ReadBytes(data, size - 1)));
    data[8] = 3;
    CHECK(!Result_Ignore(M_ReadBytes(data, size)));
    data[8] = 4;
    data[0] = 'X';
    CHECK(!Result_Ignore(M_ReadBytes(data, size)));
    data[0] = 'T';
    M_Decode(data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    m_Body[M_RECORD_SIZE] = 'X';
    data = M_Pack(2 * M_RECORD_SIZE, &size);
    CHECK(!Result_Ignore(M_ReadBytes(data, size)));
    CHECK_EQ_INT(m_Read.records[0].play_count, 17);
    CHECK_EQ_INT(m_Read.flags, 0x100);
    Allocator_Free(&g_HeapAllocator, data, size);
    data = M_Pack(M_RECORD_SIZE + 5, &size);
    CHECK(!Result_Ignore(M_ReadBytes(data, size)));
    CHECK_EQ_INT(m_Read.records[0].play_count, 17);
    Allocator_Free(&g_HeapAllocator, data, size);
}

static CHAIN_STATUS M_Reset(void *const arg)
{
    return CHAIN_RESET;
}

TEST(cached_progress_survives_reset_and_queues_a_snapshot)
{
    char *const directory = TestDir_Prepare("cached_reset");
    char *const path = TestDir_Join(directory, "scoreth11.dat");
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, directory)));
    Saves_Load();
    Random_Seed(0x1234);
    CHECK_EQ_INT(g_Random->generated, 0);
    CHECK(Result_Ignore(Game_Init()));
    CHECK_EQ_INT(g_Random->generated, 768);
    RANDOM_STATE expected;
    RandomState_Seed(&expected, 0x1234);
    for (int32_t i = 0; i < 256; i++) {
        RandomState_U16(&expected);
    }
    const uint16_t first_progress_word = RandomState_U16(&expected);
    CHECK_EQ_INT(g_Progress->settings.random[0], first_progress_word);
    for (int32_t i = 1; i < 512; i++) {
        CHECK_EQ_INT(
            g_Progress->settings.random[i], RandomState_U16(&expected));
    }
    Progress_CountPlay(1, 2);
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(Game_Tick(
        &(BUTTONS_SAMPLE) { .frame_microseconds = UINT64_C(65535999) }));
    CHECK_EQ_INT(g_Random->generated, 1536);
    CHECK_EQ_INT(g_EffectRandom->seed, 0xffff);
    RandomState_Seed(&expected, 0xffff);
    for (int32_t i = 0; i < 768; i++) {
        RandomState_U16(&expected);
    }
    CHECK_EQ_INT(g_Random->seed, expected.seed);
    CHECK_EQ_INT(Progress_GetRecord(1, 2)->play_count, 1);
    CHECK_EQ_INT(g_Progress->settings.random[0], first_progress_word);
    CHECK(!File_Exists(path));
    Progress_CountPlay(1, 2);
    CHECK(Result_Ignore(Saves_Write()));
    READER reader;
    CHECK(Result_Ignore(Reader_OpenFile(&reader, path)));
    Saves_ResetScoreFile(&m_Read);
    CHECK(Result_Ignore(Saves_ReadScoreFile(&reader, &m_Read)));
    Reader_Close(&reader);
    CHECK_EQ_INT(m_Read.records[5].play_count, 1);
    Game_Shutdown();
    CHECK(Result_Ignore(Saves_Write()));
    Saves_Free();
    Saves_Load();
    Random_Seed(0xabcd);
    Progress_Load();
    CHECK_EQ_INT(g_Random->generated, 512);
    CHECK_EQ_INT(Progress_GetRecord(1, 2)->play_count, 2);
    Saves_Free();
    NullHost_CloseFiles();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(counts_saturate_at_source_limits_and_pending_errors_are_dropped)
{
    char *const directory = TestDir_Prepare("saturation");
    char *const path = TestDir_Join(directory, "scoreth11.dat");
    Saves_ResetScoreFile(&m_File);
    SCORE_RECORD *const record = &m_File.records[5];
    record->play_count = 99999;
    record->play_frames = 215999999;
    record->clears[4] = 99999;
    record->spell_cards[174].captures = 99999;
    record->spell_cards[174].attempts = 99999;
    m_File.records[6].spell_cards[174] = record->spell_cards[174];
    size_t size = 0;
    uint8_t *const data = M_Write(&size);
    TestDir_Write(path, data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, directory)));
    Saves_Load();
    Progress_Load();
    Progress_CountPlay(1, 2);
    Progress_CountPlayFrame(1, 2);
    Progress_CountClear(1, 2, 4);
    Progress_CountSpellCapture(1, 2, 174);
    Progress_CountSpellAttempt(1, 2, 174, "Last");
    const SCORE_RECORD *const live = Progress_GetRecord(1, 2);
    CHECK_EQ_INT(live->play_count, 99999);
    CHECK_EQ_INT(live->play_frames, 215999999);
    CHECK_EQ_INT(live->clears[4], 99999);
    CHECK_EQ_INT(live->spell_cards[174].captures, 99999);
    CHECK_EQ_INT(g_Progress->records[6].spell_cards[174].attempts, 99999);
    Progress_Save();
    NullHost_CloseFiles();
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, nullptr)));
    CHECK(!Result_Ignore(Saves_Write()));
    CHECK(Result_Ignore(Saves_Write()));
    Saves_Free();
    NullHost_CloseFiles();
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(every_disk_field_round_trips_without_native_struct_padding)
{
    Saves_ResetScoreFile(&m_File);
    m_File.flags = 0x321;
    for (int32_t shot = 0; shot < 7; shot++) {
        SCORE_RECORD *const record = &m_File.records[shot];
        record->play_count = shot + 7;
        record->play_frames = shot + 8;
        for (int32_t d = 0; d < 5; d++) {
            record->clears[d] = shot + d;
            for (int32_t i = 0; i < 10; i++) {
                HIGH_SCORE *const entry = &record->high_scores[d][i];
                entry->score = shot * 100 + d * 10 + i;
                entry->stage = 8;
                entry->continues = 9;
                memcpy(entry->name, "SYNTH   ", 9);
                entry->reserved = 0xaa;
                entry->date = -INT64_C(0x123456789) + i;
                entry->slowdown = 1.5f;
            }
        }
        for (int32_t d = 0; d < 4; d++) {
            for (int32_t stage = 0; stage < 6; stage++) {
                PRACTICE_SCORE *const practice = &record->practice[d][stage];
                practice->score = shot * 100 + d * 10 + stage;
                practice->cleared = true;
                practice->open = true;
                practice->reserved_06[0] = 0xab;
                practice->reserved_06[1] = 0xcd;
            }
        }
        for (int32_t i = 0; i < 175; i++) {
            SPELL_CARD_HISTORY *const card = &record->spell_cards[i];
            memset(card->name, 'X', sizeof(card->name));
            card->captures = i;
            card->attempts = i + shot;
            card->index = i;
            card->difficulty = i % 5;
        }
    }
    SCORE_SETTINGS *const settings = &m_File.settings;
    memcpy(settings->last_name, "LAST    ", 9);
    settings->reserved_15 = 0x85;
    memset(settings->bad_endings, 0x91, sizeof(settings->bad_endings));
    memset(settings->cleared, 0x81, sizeof(settings->cleared));
    settings->any_cleared = 0x11;
    memset(settings->reserved_23, 0x44, sizeof(settings->reserved_23));
    for (int32_t i = 0; i < 32; i++) {
        settings->bgm_heard[i] = i % 2 != 0;
    }
    for (int32_t i = 0; i < 512; i++) {
        settings->random[i] = (uint16_t)(i * 77);
    }
    memset(settings->reserved_446, 0x99, sizeof(settings->reserved_446));
    size_t size = 0;
    uint8_t *const data = M_Write(&size);
    CHECK(Result_Ignore(M_ReadBytes(data, size)));
    CHECK(memcmp(&m_File, &m_Read, sizeof(m_File)) == 0);
    Allocator_Free(&g_HeapAllocator, data, size);
}

TEST(a_supplied_score_file_preserves_every_decoded_section)
{
    const char *const path = getenv("TH11_SCORE_FILE");
    if (path == nullptr || *path == '\0') {
        TEST_SKIP("set TH11_SCORE_FILE to a score file");
    }
    READER reader;
    if (!Result_Log(Reader_OpenFile(&reader, path), LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot open the supplied score file");
        return;
    }
    const size_t size = Reader_Remaining(&reader);
    if (size < 0x18 || size > 16u * 1024u * 1024u) {
        Reader_Close(&reader);
        TEST_FAIL("the supplied score file must be 24 bytes to 16 MiB");
        return;
    }
    uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    const bool read = Result_Log(Reader_Result(&reader), LOG_LEVEL_ERROR);
    Reader_Close(&reader);
    if (!read) {
        Mem_Free(data);
        TEST_FAIL("cannot read the supplied score file");
        return;
    }
    const bool loaded = Result_Log(M_ReadBytes(data, size), LOG_LEVEL_ERROR);
    CHECK(loaded);
    if (!loaded) {
        Mem_Free(data);
        return;
    }
    CHECK_EQ_INT(M_U32(data), 0x31314854);
    CHECK_EQ_INT(M_U32(data + 4), size);
    CHECK_EQ_INT(M_U32(data + 12), m_Read.flags);
    CHECK_EQ_INT(M_U32(data + 20), M_BODY_SIZE);
    M_Decode(data, size);
    Mem_Free(data);
    int32_t open = 0;
    for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
        const uint8_t *const section = m_Body + shot * M_RECORD_SIZE;
        CHECK_EQ_INT(M_U32(section), 0x5243);
        CHECK_EQ_INT(M_U32(section + 8), M_RECORD_SIZE);
        CHECK_EQ_INT(M_U32(section + 12), shot);
        uint32_t checksum = 0;
        for (size_t i = 8; i < M_RECORD_SIZE; i++) {
            checksum += section[i];
        }
        CHECK_EQ_INT(M_U32(section + 4), checksum);
        const SCORE_RECORD *const record = &m_Read.records[shot];
        CHECK_EQ_INT(M_U32(section + 0x588), record->play_count);
        CHECK_EQ_INT(M_U32(section + 0x58c), record->play_frames);
        CHECK_EQ_INT(
            M_U32(section + 0x664 + 174 * 0x90 + 0x80),
            record->spell_cards[174].captures);
        for (int32_t d = 0; d < SCORE_DIFFICULTY_EXTRA; d++) {
            for (int32_t s = 0; s < PRACTICE_STAGE_COUNT; s++) {
                CHECK_EQ_INT(
                    section[0x5a4 + (d * 6 + s) * 8 + 5] != 0,
                    record->practice[d][s].open);
                open += record->practice[d][s].open ? 1 : 0;
            }
        }
    }
    const uint8_t *const settings = m_Body + 7 * M_RECORD_SIZE;
    CHECK_EQ_INT(M_U32(settings), 0x5453);
    CHECK_EQ_INT(M_U32(settings + 8), M_SETTINGS_SIZE);
    uint32_t checksum = 0;
    for (size_t i = 8; i < M_SETTINGS_SIZE; i++) {
        checksum += settings[i];
    }
    CHECK_EQ_INT(M_U32(settings + 4), checksum);
    CHECK_EQ_INT(settings[0x21], m_Read.settings.cleared[1][2]);
    uint8_t *const original = Mem_Dup(m_Body, sizeof(m_Body));
    m_File = m_Read;
    size_t written_size = 0;
    uint8_t *const written = M_Write(&written_size);
    CHECK(Result_Ignore(M_ReadBytes(written, written_size)));
    CHECK(memcmp(&m_File, &m_Read, sizeof(m_File)) == 0);
    M_Decode(written, written_size);
    CHECK(memcmp(original, m_Body, sizeof(m_Body)) == 0);
    Allocator_Free(&g_HeapAllocator, written, written_size);
    Mem_Free(original);
    printf(
        "    supplied score: 7 CR sections, 1 ST section, %d open practices\n",
        open);
}
