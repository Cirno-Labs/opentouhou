#include "th02/assets/loaders/saves.h"

#include "th02/session.h"

#include "core/base/assert.h"
#include "core/vfs/mount.h"

#include <string.h>

#define PAYLOAD_SIZE (HIGH_SCORE_CHUNK_SIZE - 4)

static const int16_t m_ClearMarkers[3] = { 318, 118, 218 };

static uint32_t M_ScoreSum(const HIGH_SCORE_LIST *const list)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        sum += (uint32_t)list->entries[i].score;
    }
    return sum;
}

static uint8_t M_NameSum(const HIGH_SCORE_LIST *const list)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        sum = (uint8_t)(sum + list->entries[i].name_glyphs[0]);
    }
    return sum;
}

static uint8_t M_StageSum(const HIGH_SCORE_LIST *const list)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        sum = (uint8_t)(sum + list->entries[i].stage);
    }
    return sum;
}

// Fills the factory lists, names of six bullet glyphs dated 1900-01-01,
// with no clears.
static void M_DefaultHighScores(HIGH_SCORES *const high_scores)
{
    memset(high_scores, 0, sizeof(*high_scores));
    for (size_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
            HIGH_SCORE *const entry =
                &high_scores->lists[difficulty].entries[place];
            entry->score = 10000 - (int32_t)place * 1000;
            memset(entry->name_glyphs, 0xda, HIGH_SCORE_NAME_GLYPHS - 1);
            entry->stage = 5 - place / 2;
            entry->shot_type = SHOT_TYPE_DEFENSE;
            entry->year = 1900;
            entry->day = entry->month = 1;
        }
    }
}

// Reads one chunk, checking its checksums but not its field ranges.
static RESULT M_ReadChunk(READER *const reader, HIGH_SCORE_LIST *const out)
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
    HIGH_SCORE_LIST list = {};
    list.clear_marker = Reader_ReadI16(&payload);
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        list.entries[i].score = Reader_ReadI32(&payload);
    }
    const uint32_t expected_score = Reader_ReadU32(&payload);
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        Reader_ReadBytes(
            &payload, list.entries[i].name_glyphs, HIGH_SCORE_NAME_GLYPHS);
    }
    const uint8_t expected_name = Reader_ReadU8(&payload);
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        list.entries[i].stage = Reader_ReadU8(&payload);
    }
    const uint8_t expected_stage = Reader_ReadU8(&payload);
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        HIGH_SCORE *const entry = &list.entries[i];
        entry->year = Reader_ReadI16(&payload);
        entry->day = Reader_ReadU8(&payload);
        entry->month = Reader_ReadU8(&payload);
    }
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        list.entries[i].shot_type = Reader_ReadU8(&payload);
    }
    const RESULT result = Reader_Result(&payload);
    Reader_Close(&payload);
    MUST(result);
    FAIL_IF(
        sum != expected_section || M_ScoreSum(&list) != expected_score
            || M_NameSum(&list) != expected_name
            || M_StageSum(&list) != expected_stage,
        "Invalid HUUHI.DAT section checksums");
    *out = list;
    return OK;
}

static RESULT M_WriteChunk(
    WRITER *const writer, const HIGH_SCORE_LIST *const list)
{
    MUST(Writer_Result(writer));
    WRITER payload;
    Writer_OpenBuffer(&payload, &g_HeapAllocator, nullptr);
    Writer_WriteI16(&payload, list->clear_marker);
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        Writer_WriteI32(&payload, list->entries[i].score);
    }
    Writer_WriteU32(&payload, M_ScoreSum(list));
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        Writer_WriteBytes(
            &payload, list->entries[i].name_glyphs, HIGH_SCORE_NAME_GLYPHS);
    }
    Writer_WriteU8(&payload, M_NameSum(list));
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        Writer_WriteU8(&payload, list->entries[i].stage);
    }
    Writer_WriteU8(&payload, M_StageSum(list));
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        const HIGH_SCORE *const entry = &list->entries[i];
        Writer_WriteI16(&payload, entry->year);
        Writer_WriteU8(&payload, entry->day);
        Writer_WriteU8(&payload, entry->month);
    }
    for (size_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        Writer_WriteU8(&payload, list->entries[i].shot_type);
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

// Reads all five chunks, Extra included; failure leaves out unchanged.
static RESULT M_ReadHighScores(READER *const reader, HIGH_SCORES *const out)
{
    HIGH_SCORES high_scores = {};
    for (size_t i = 0; i < HIGH_SCORE_LIST_COUNT; i++) {
        MUST(M_ReadChunk(reader, &high_scores.lists[i]));
    }
    *out = high_scores;
    return OK;
}

static RESULT M_WriteHighScores(
    WRITER *const writer, const HIGH_SCORES *const high_scores)
{
    for (size_t i = 0; i < HIGH_SCORE_LIST_COUNT; i++) {
        MUST(M_WriteChunk(writer, &high_scores->lists[i]));
    }
    return OK;
}

void Saves_GetClears(const HIGH_SCORES *const high_scores, CLEARS *const out)
{
    out->extra_unlocked = true;
    for (size_t i = 0; i < 3; i++) {
        out->game[i] = high_scores->lists[i].clear_marker == m_ClearMarkers[i];
        out->extra[i] =
            ((uint16_t)high_scores->lists[3].clear_marker & (1u << i)) != 0;
        out->extra_unlocked &= out->game[i];
    }
}

int8_t Saves_MarkClear(
    HIGH_SCORES *const high_scores, const uint8_t shot_type, const bool extra,
    const uint16_t continues_used)
{
    ASSERT(shot_type < SHOT_TYPE_COUNT);
    if (extra) {
        const uint32_t bit = 1u << shot_type;
        high_scores->lists[3].clear_marker =
            (int16_t)((uint16_t)high_scores->lists[3].clear_marker | bit);
        return 3;
    }
    if (continues_used != 0) {
        return -1;
    }
    high_scores->lists[shot_type].clear_marker = m_ClearMarkers[shot_type];
    return shot_type;
}

RESULT Saves_SaveHighScores(
    VFS *const user_files, const HIGH_SCORES *const high_scores)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const RESULT encoded = M_WriteHighScores(&writer, high_scores);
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

RESULT Saves_LoadHighScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    const bool user_exists = Vfs_Exists(user_files, "HUUHI.DAT");
    VFS *const source = user_exists ? user_files : original_files;
    HIGH_SCORES high_scores;
    if (user_exists
        || (!Vfs_Exists(user_files, "config.ini")
            && Vfs_Exists(original_files, "HUUHI.DAT"))) {
        READER reader;
        MUST(Vfs_Open(source, "HUUHI.DAT", VFS_STREAM, &reader));
        const RESULT result = M_ReadHighScores(&reader, &high_scores);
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
        M_DefaultHighScores(&high_scores);
    }
    if (!user_exists) {
        MUST(Saves_SaveHighScores(user_files, &high_scores));
    }
    *out = high_scores;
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
