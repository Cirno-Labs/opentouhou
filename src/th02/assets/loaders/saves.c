#include "th02/assets/loaders/saves.h"

#include "th02/session.h"

#include "core/base/assert.h"
#include "core/vfs/open.h"

#include <string.h>

#define PAYLOAD_SIZE (HIGH_SCORES_SECTION_SIZE - 4)

static const int16_t m_ClearMarkers[3] = { 318, 118, 218 };

static uint32_t M_ScoreSum(const HIGH_SCORE_SECTION *const section)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        sum += (uint32_t)section->records[i].score;
    }
    return sum;
}

static uint8_t M_NameSum(const HIGH_SCORE_SECTION *const section)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        sum = (uint8_t)(sum + section->records[i].name_glyphs[0]);
    }
    return sum;
}

static uint8_t M_StageSum(const HIGH_SCORE_SECTION *const section)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        sum = (uint8_t)(sum + section->records[i].stage);
    }
    return sum;
}

// Fills the factory tables, names of six bullet glyphs dated 1900-01-01,
// with no clears.
static void M_DefaultScores(HIGH_SCORES *const scores)
{
    memset(scores, 0, sizeof(*scores));
    for (size_t rank = 0; rank < HIGH_SCORES_SECTIONS; rank++) {
        for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
            HIGH_SCORE_RECORD *const record =
                &scores->sections[rank].records[place];
            record->score = 10000 - (int32_t)place * 1000;
            memset(record->name_glyphs, 0xda, HIGH_SCORES_NAME_GLYPHS - 1);
            record->stage = 5 - place / 2;
            record->shot_type = SHOT_TYPE_DEFENSE;
            record->year = 1900;
            record->day = record->month = 1;
        }
    }
}

// Reads one section, checking its checksums but not its field ranges.
static RESULT M_ReadSection(READER *const reader, HIGH_SCORE_SECTION *const out)
{
    MUST(Reader_Result(reader));
    uint8_t bytes[PAYLOAD_SIZE];
    Reader_ReadBytes(reader, bytes, sizeof(bytes));
    const uint32_t expected_section = Reader_ReadU32(reader);
    MUST(Reader_Result(reader));
    uint32_t sum = 0;
    for (size_t i = 0; i < sizeof(bytes); i++) {
        bytes[i] = (uint8_t)(bytes[i] - 0x12);
        sum += bytes[i];
    }
    READER payload;
    Reader_OpenBuffer(&payload, bytes, sizeof(bytes), nullptr);
    HIGH_SCORE_SECTION section = {};
    section.cleared = Reader_ReadI16(&payload);
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        section.records[i].score = Reader_ReadI32(&payload);
    }
    const uint32_t expected_score = Reader_ReadU32(&payload);
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        Reader_ReadBytes(
            &payload, section.records[i].name_glyphs, HIGH_SCORES_NAME_GLYPHS);
    }
    const uint8_t expected_name = Reader_ReadU8(&payload);
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        section.records[i].stage = Reader_ReadU8(&payload);
    }
    const uint8_t expected_stage = Reader_ReadU8(&payload);
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        HIGH_SCORE_RECORD *const record = &section.records[i];
        record->year = Reader_ReadI16(&payload);
        record->day = Reader_ReadU8(&payload);
        record->month = Reader_ReadU8(&payload);
    }
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        section.records[i].shot_type = Reader_ReadU8(&payload);
    }
    const RESULT result = Reader_Result(&payload);
    Reader_Close(&payload);
    MUST(result);
    FAIL_IF(
        sum != expected_section || M_ScoreSum(&section) != expected_score
            || M_NameSum(&section) != expected_name
            || M_StageSum(&section) != expected_stage,
        "Invalid HUUHI.DAT section checksums");
    *out = section;
    return OK;
}

static RESULT M_WriteSection(
    WRITER *const writer, const HIGH_SCORE_SECTION *const section)
{
    MUST(Writer_Result(writer));
    WRITER payload;
    Writer_OpenBuffer(&payload, &g_HeapAllocator, nullptr);
    Writer_WriteI16(&payload, section->cleared);
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        Writer_WriteI32(&payload, section->records[i].score);
    }
    Writer_WriteU32(&payload, M_ScoreSum(section));
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        Writer_WriteBytes(
            &payload, section->records[i].name_glyphs, HIGH_SCORES_NAME_GLYPHS);
    }
    Writer_WriteU8(&payload, M_NameSum(section));
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        Writer_WriteU8(&payload, section->records[i].stage);
    }
    Writer_WriteU8(&payload, M_StageSum(section));
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        const HIGH_SCORE_RECORD *const record = &section->records[i];
        Writer_WriteI16(&payload, record->year);
        Writer_WriteU8(&payload, record->day);
        Writer_WriteU8(&payload, record->month);
    }
    for (size_t i = 0; i < HIGH_SCORES_PLACES; i++) {
        Writer_WriteU8(&payload, section->records[i].shot_type);
    }
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&payload, &size);
    const RESULT result = Writer_Close(&payload);
    if (!IS_OK(result)) {
        Mem_Free(bytes);
        return result;
    }
    uint32_t sum = 0;
    for (size_t i = 0; i < size; i++) {
        sum += bytes[i];
        bytes[i] = (uint8_t)(bytes[i] + 0x12);
    }
    Writer_WriteBytes(writer, bytes, size);
    Writer_WriteU32(writer, sum);
    Mem_Free(bytes);
    return Writer_Result(writer);
}

// Reads all five sections, Extra included; failure leaves out unchanged.
static RESULT M_ReadScores(READER *const reader, HIGH_SCORES *const out)
{
    HIGH_SCORES scores = {};
    for (size_t i = 0; i < HIGH_SCORES_SECTIONS; i++) {
        MUST(M_ReadSection(reader, &scores.sections[i]));
    }
    *out = scores;
    return OK;
}

static RESULT M_WriteScores(
    WRITER *const writer, const HIGH_SCORES *const scores)
{
    for (size_t i = 0; i < HIGH_SCORES_SECTIONS; i++) {
        MUST(M_WriteSection(writer, &scores->sections[i]));
    }
    return OK;
}

void Saves_GetClears(
    const HIGH_SCORES *const scores, HIGH_SCORE_CLEARS *const out)
{
    out->extra_unlocked = true;
    for (size_t i = 0; i < 3; i++) {
        out->game[i] = scores->sections[i].cleared == m_ClearMarkers[i];
        out->extra[i] =
            ((uint16_t)scores->sections[3].cleared & (1u << i)) != 0;
        out->extra_unlocked &= out->game[i];
    }
}

int8_t Saves_RecordClear(
    HIGH_SCORES *const scores, const uint8_t shot_type, const bool extra,
    const uint16_t continues_used)
{
    ASSERT(shot_type < SHOT_TYPE_COUNT);
    if (extra) {
        scores->sections[3].cleared =
            (int16_t)((uint16_t)scores->sections[3].cleared
                      | (1u << shot_type));
        return 3;
    }
    if (continues_used != 0) {
        return -1;
    }
    scores->sections[shot_type].cleared = m_ClearMarkers[shot_type];
    return shot_type;
}

RESULT Saves_SaveScores(VFS *const user_files, const HIGH_SCORES *const scores)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const RESULT encoded = M_WriteScores(&writer, scores);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    const RESULT closed = Writer_Close(&writer);
    if (!IS_OK(encoded)) {
        Result_Ignore(closed);
        Mem_Free(bytes);
        return encoded;
    }
    if (!IS_OK(closed)) {
        Mem_Free(bytes);
        return closed;
    }
    const RESULT result = Vfs_Write(user_files, "HUUHI.DAT", bytes, size);
    Mem_Free(bytes);
    return result;
}

RESULT Saves_LoadScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    const bool user_exists = Vfs_Exists(user_files, "HUUHI.DAT");
    VFS *const source = user_exists ? user_files : original_files;
    HIGH_SCORES scores;
    if (user_exists
        || (!Vfs_Exists(user_files, "config.ini")
            && Vfs_Exists(original_files, "HUUHI.DAT"))) {
        READER reader;
        MUST(Vfs_Open(source, "HUUHI.DAT", VFS_STREAM, &reader));
        const RESULT result = M_ReadScores(&reader, &scores);
        Reader_Close(&reader);
        if (!IS_OK(result)) {
            if (user_exists) {
                const RESULT removed = Vfs_Remove(user_files, "HUUHI.DAT");
                if (!IS_OK(removed)) {
                    Result_Ignore(result);
                    return removed;
                }
                Result_Ignore(result);
                return FAIL("Removed corrupt HUUHI.DAT; restart the game");
            }
            return result;
        }
    } else {
        M_DefaultScores(&scores);
    }
    if (!user_exists) {
        MUST(Saves_SaveScores(user_files, &scores));
    }
    *out = scores;
    return OK;
}

static RESULT M_ReadSettings(READER *const reader, SETTINGS *const out)
{
    SETTINGS settings;
    Config_SetDefaults(&g_SettingsSchema, &settings);
    settings.difficulty = Reader_ReadI8(reader);
    settings.music = Reader_ReadI8(reader);
    settings.bombs = Reader_ReadI8(reader);
    settings.lives = Reader_ReadI8(reader);
    const uint8_t reduce_effects = Reader_ReadU8(reader);
    Reader_Skip(reader, 3);
    MUST(Reader_Result(reader));
    FAIL_IF(
        settings.difficulty < DIFFICULTY_EASY
            || settings.difficulty > DIFFICULTY_LUNATIC,
        "Invalid huuma.cfg difficulty: %d", settings.difficulty);
    FAIL_IF(
        settings.music < SETTINGS_MUSIC_OFF
            || settings.music > SETTINGS_MUSIC_MIDI,
        "Invalid huuma.cfg music mode: %d", settings.music);
    FAIL_IF(
        settings.bombs < 0 || settings.bombs > 3, "Invalid huuma.cfg bombs: %d",
        settings.bombs);
    FAIL_IF(
        settings.lives < 0 || settings.lives > 4,
        "Invalid huuma.cfg spare lives: %d", settings.lives);
    FAIL_IF(
        reduce_effects > 1, "Invalid huuma.cfg effect flag: %u",
        reduce_effects);
    settings.reduce_effects = reduce_effects != 0;
    *out = settings;
    return OK;
}

RESULT Saves_ImportSettings(
    VFS *const original_files, const VFS *const user_files,
    SETTINGS *const settings)
{
    if (Vfs_Exists(user_files, "config.ini")
        || !Vfs_Exists(original_files, "huuma.cfg")) {
        return OK;
    }
    READER reader;
    MUST(Vfs_Open(original_files, "huuma.cfg", VFS_STREAM, &reader));
    const RESULT result = M_ReadSettings(&reader, settings);
    Reader_Close(&reader);
    return result;
}
