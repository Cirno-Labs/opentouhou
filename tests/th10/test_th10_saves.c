#include "tests/test.h"
#include "th10/saves.h"

#include "core/base/memory.h"

#include <string.h>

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
