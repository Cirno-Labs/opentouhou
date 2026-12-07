#include "th03/assets/loaders/saves.h"

#include "th03/session.h"

#include "core/io/writer.h"
#include "pc98/zun/random.h"

#include <string.h>

#define M_SECTION_SIZE 206
#define M_DIGIT_ZERO 32

static char M_NameByte(const uint8_t glyph)
{
    if (glyph <= 12) {
        return (char)('A' + glyph);
    }
    if (glyph >= 16 && glyph <= 28) {
        return (char)('N' + glyph - 16);
    }
    if (glyph >= 32 && glyph <= 41) {
        return (char)('0' + glyph - 32);
    }
    switch (glyph) {
    case 14:
        return ' ';
    case 42:
        return '.';
    case 43:
        return ',';
    case 44:
        return '!';
    case 45:
        return '?';
    default:
        return '\0';
    }
}

static uint8_t M_NameGlyph(const char byte)
{
    if (byte >= 'A' && byte <= 'M') {
        return (uint8_t)(byte - 'A');
    }
    if (byte >= 'N' && byte <= 'Z') {
        return (uint8_t)(byte - 'N' + 16);
    }
    if (byte >= '0' && byte <= '9') {
        return (uint8_t)(byte - '0' + M_DIGIT_ZERO);
    }
    switch (byte) {
    case ' ':
        return 14;
    case '.':
        return 42;
    case ',':
        return 43;
    case '!':
        return 44;
    case '?':
        return 45;
    default:
        return 255;
    }
}

static RESULT M_ReadChunk(READER *const reader, HIGH_SCORE_LIST *const out)
{
    uint8_t bytes[M_SECTION_SIZE];
    Reader_ReadBytes(reader, bytes, sizeof(bytes));
    MUST(Reader_Result(reader));
    const uint8_t key1 = bytes[204];
    const uint8_t key2 = bytes[205];
    for (size_t i = 0; i < 203; i++) {
        const uint8_t next = bytes[i + 1];
        const uint8_t rotated = (uint8_t)((next >> 3) | (next << 5));
        bytes[i] = (uint8_t)(bytes[i] + key1 + (rotated ^ key2));
    }
    bytes[203] = (uint8_t)(bytes[203] + key1 + key2);
    uint16_t sum = 0;
    for (size_t i = 2; i < sizeof(bytes); i++) {
        sum = (uint16_t)(sum + bytes[i]);
    }
    READER payload;
    Reader_OpenBuffer(&payload, bytes, sizeof(bytes), nullptr);
    const uint16_t expected = Reader_ReadU16(&payload);
    HIGH_SCORE_LIST list = {};
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        for (size_t letter = 0; letter < HIGH_SCORE_NAME_LENGTH; letter++) {
            list.entries[place].name[HIGH_SCORE_NAME_LENGTH - 1 - letter] =
                M_NameByte(Reader_ReadU8(&payload));
        }
    }
    list.clear_marker = Reader_ReadU8(&payload);
    list.reserved = Reader_ReadU8(&payload);
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        HIGH_SCORE *const entry = &list.entries[place];
        entry->continues = (uint8_t)(Reader_ReadU8(&payload) - M_DIGIT_ZERO);
        uint32_t power = 1;
        for (size_t digit = 0; digit < 8; digit++) {
            const uint8_t value =
                (uint8_t)(Reader_ReadU8(&payload) - M_DIGIT_ZERO);
            if (value > 9) {
                entry->score = UINT32_MAX;
            } else if (entry->score != UINT32_MAX) {
                entry->score += power * value;
            }
            power *= 10;
        }
        entry->leading_digit =
            (uint8_t)(Reader_ReadU8(&payload) - M_DIGIT_ZERO);
    }
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        list.entries[place].character = Reader_ReadU8(&payload);
    }
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        const uint8_t glyph = Reader_ReadU8(&payload);
        list.entries[place].stage = glyph == 48 //
            ? STAGE_CLEAR
            : glyph >= M_DIGIT_ZERO && glyph <= M_DIGIT_ZERO + 9
                ? glyph - M_DIGIT_ZERO
                : UINT8_MAX;
    }
    Reader_ReadBytes(&payload, list.keys, sizeof(list.keys));
    const RESULT result = Reader_Result(&payload);
    Reader_Close(&payload);
    MUST(result);
    FAIL_IF(sum != expected, "Invalid YUME.NEM section checksum");
    *out = list;
    return OK;
}

static RESULT M_Validate(const HIGH_SCORE_LIST *const list)
{
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        const HIGH_SCORE *const entry = &list->entries[place];
        for (size_t letter = 0; letter < HIGH_SCORE_NAME_LENGTH; letter++) {
            FAIL_IF(
                M_NameGlyph(entry->name[letter]) == 255,
                "Invalid YUME.NEM name at place %zu", place);
        }
        FAIL_IF(
            entry->name[HIGH_SCORE_NAME_LENGTH] != '\0',
            "Invalid YUME.NEM name length at place %zu", place);
        FAIL_IF(
            entry->score > 99999999 || entry->continues > 9
                || entry->leading_digit > 9,
            "Invalid YUME.NEM score at place %zu", place);
        FAIL_IF(
            entry->character > 9, "Invalid YUME.NEM character at place %zu",
            place);
        FAIL_IF(
            entry->stage > STAGE_ENDING && entry->stage != STAGE_CLEAR,
            "Invalid YUME.NEM stage at place %zu", place);
    }
    return OK;
}

static RESULT M_ReadHighScores(READER *const reader, HIGH_SCORES *const out)
{
    FAIL_IF(
        Reader_Remaining(reader) != HIGH_SCORE_LIST_COUNT * M_SECTION_SIZE,
        "Invalid YUME.NEM size");
    HIGH_SCORES high_scores = {};
    for (size_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        MUST(M_ReadChunk(reader, &high_scores.lists[difficulty]));
        MUST(M_Validate(&high_scores.lists[difficulty]));
    }
    *out = high_scores;
    return OK;
}

static void M_WriteChunk(
    WRITER *const writer, const HIGH_SCORE_LIST *const list)
{
    WRITER payload;
    Writer_OpenBuffer(&payload, &g_HeapAllocator, nullptr);
    Writer_WriteU16(&payload, 0);
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        for (size_t letter = 0; letter < HIGH_SCORE_NAME_LENGTH; letter++) {
            Writer_WriteU8(
                &payload,
                M_NameGlyph(list->entries[place]
                                .name[HIGH_SCORE_NAME_LENGTH - 1 - letter]));
        }
    }
    Writer_WriteU8(&payload, list->clear_marker);
    Writer_WriteU8(&payload, list->reserved);
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        const HIGH_SCORE *const entry = &list->entries[place];
        Writer_WriteU8(&payload, entry->continues + M_DIGIT_ZERO);
        uint32_t score = entry->score;
        for (size_t digit = 0; digit < 8; digit++) {
            Writer_WriteU8(&payload, score % 10 + M_DIGIT_ZERO);
            score /= 10;
        }
        Writer_WriteU8(&payload, entry->leading_digit + M_DIGIT_ZERO);
    }
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        Writer_WriteU8(&payload, list->entries[place].character);
    }
    for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        const uint8_t stage = list->entries[place].stage;
        Writer_WriteU8(
            &payload, stage == STAGE_CLEAR ? 48 : stage + M_DIGIT_ZERO);
    }
    Writer_WriteBytes(&payload, list->keys, sizeof(list->keys));
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&payload, &size);
    Result_Ignore(Writer_Close(&payload));
    uint16_t sum = 0;
    for (size_t i = 2; i < size; i++) {
        sum = (uint16_t)(sum + bytes[i]);
    }
    bytes[0] = (uint8_t)sum;
    bytes[1] = (uint8_t)(sum >> 8);
    uint8_t feedback = list->keys[1];
    for (int32_t i = 203; i >= 0; i--) {
        bytes[i] = (uint8_t)(bytes[i] - list->keys[0] - feedback);
        const uint8_t value = bytes[i];
        feedback = (uint8_t)((value >> 3) | (value << 5)) ^ list->keys[1];
    }
    Writer_WriteBytes(writer, bytes, size);
    Mem_Free(bytes);
}

static void M_DefaultHighScores(HIGH_SCORES *const high_scores)
{
    memset(high_scores, 0, sizeof(*high_scores));
    for (size_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        HIGH_SCORE_LIST *const list = &high_scores->lists[difficulty];
        list->clear_marker = 18;
        for (size_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
            HIGH_SCORE *const entry = &list->entries[place];
            memset(entry->name, '.', HIGH_SCORE_NAME_LENGTH);
            entry->score = 1000 - (uint32_t)place * 100;
            entry->stage = 1;
        }
    }
}

static RESULT M_ReadSettings(READER *const reader, SETTINGS *const out)
{
    FAIL_IF(Reader_Remaining(reader) != 8, "Invalid YUME.CFG size");
    SETTINGS settings = *out;
    settings.music = Reader_ReadU8(reader);
    settings.keys = Reader_ReadU8(reader);
    settings.difficulty = Reader_ReadU8(reader);
    Reader_Skip(reader, 5);
    MUST(Reader_Result(reader));
    FAIL_IF(settings.music > 2, "Invalid YUME.CFG music mode");
    FAIL_IF(settings.keys > 2, "Invalid YUME.CFG key mode");
    FAIL_IF(settings.difficulty > DIFFICULTY_LUNATIC, "Invalid YUME.CFG rank");
    *out = settings;
    return OK;
}

RESULT Saves_SaveHighScores(
    VFS *const user_files, const HIGH_SCORES *const high_scores)
{
    for (size_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        MUST(M_Validate(&high_scores->lists[difficulty]));
    }
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    for (size_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        M_WriteChunk(&writer, &high_scores->lists[difficulty]);
    }
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    const RESULT result = Vfs_Write(user_files, "YUME.NEM", bytes, size);
    Mem_Free(bytes);
    return result;
}

RESULT Saves_LoadHighScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    const bool user_exists = Vfs_Exists(user_files, "YUME.NEM");
    HIGH_SCORES high_scores;
    if (user_exists
        || (!Vfs_Exists(user_files, "config.ini")
            && Vfs_Exists(original_files, "YUME.NEM"))) {
        READER reader;
        MUST(Vfs_Open(
            user_exists ? user_files : original_files, "YUME.NEM", VFS_STREAM,
            &reader));
        const RESULT result = M_ReadHighScores(&reader, &high_scores);
        Reader_Close(&reader);
        MUST(result);
    } else {
        M_DefaultHighScores(&high_scores);
    }
    if (!user_exists) {
        MUST(Saves_SaveHighScores(user_files, &high_scores));
    }
    *out = high_scores;
    return OK;
}

bool Saves_AreCharactersUnlocked(const HIGH_SCORES *const high_scores)
{
    for (size_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        if (high_scores->lists[difficulty].clear_marker == 99) {
            return true;
        }
    }
    return false;
}

void Saves_PrepareList(
    HIGH_SCORE_LIST *const list, RANDOM_STATE *const random,
    const uint8_t stage, const uint8_t credits)
{
    list->keys[0] = (uint8_t)RandomState_U15(random);
    list->keys[1] = (uint8_t)RandomState_U15(random);
    list->reserved = (uint8_t)RandomState_U15(random);
    if (stage == STAGE_CLEAR && credits == 3) {
        list->clear_marker = 99;
    }
}

RESULT Saves_ImportSettings(
    VFS *const original_files, const VFS *const user_files,
    SETTINGS *const settings)
{
    if (Vfs_Exists(user_files, "config.ini")
        || !Vfs_Exists(original_files, "yume.cfg")) {
        return OK;
    }
    READER reader;
    MUST(Vfs_Open(original_files, "yume.cfg", VFS_STREAM, &reader));
    const RESULT result = M_ReadSettings(&reader, settings);
    Reader_Close(&reader);
    return result;
}
