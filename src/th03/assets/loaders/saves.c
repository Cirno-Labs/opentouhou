#include "th03/assets/loaders/saves.h"

#include "th03/session.h"

#include "core/io/writer.h"
#include "pc98/zun/master_rng.h"

#include <string.h>

#define M_SECTION_SIZE 206
#define M_DIGIT_ZERO 32

static char M_NameCharacter(const uint8_t glyph)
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

static uint8_t M_NameGlyph(const char character)
{
    if (character >= 'A' && character <= 'M') {
        return (uint8_t)(character - 'A');
    }
    if (character >= 'N' && character <= 'Z') {
        return (uint8_t)(character - 'N' + 16);
    }
    if (character >= '0' && character <= '9') {
        return (uint8_t)(character - '0' + M_DIGIT_ZERO);
    }
    switch (character) {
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

static RESULT M_ReadSection(READER *const reader, HIGH_SCORE_SECTION *const out)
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
    HIGH_SCORE_SECTION section = {};
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        for (size_t letter = 0; letter < HIGH_SCORES_NAME_LENGTH; letter++) {
            section.records[place].name[HIGH_SCORES_NAME_LENGTH - 1 - letter] =
                M_NameCharacter(Reader_ReadU8(&payload));
        }
    }
    section.cleared = Reader_ReadU8(&payload);
    section.reserved = Reader_ReadU8(&payload);
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        HIGH_SCORE_RECORD *const record = &section.records[place];
        record->continues = (uint8_t)(Reader_ReadU8(&payload) - M_DIGIT_ZERO);
        uint32_t power = 1;
        for (size_t digit = 0; digit < 8; digit++) {
            const uint8_t value =
                (uint8_t)(Reader_ReadU8(&payload) - M_DIGIT_ZERO);
            if (value > 9) {
                record->score = UINT32_MAX;
            } else if (record->score != UINT32_MAX) {
                record->score += power * value;
            }
            power *= 10;
        }
        record->leading_digit =
            (uint8_t)(Reader_ReadU8(&payload) - M_DIGIT_ZERO);
    }
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        section.records[place].character = Reader_ReadU8(&payload);
    }
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        const uint8_t glyph = Reader_ReadU8(&payload);
        section.records[place].stage = glyph == 48 //
            ? STAGE_CLEAR
            : glyph >= M_DIGIT_ZERO && glyph <= M_DIGIT_ZERO + 9
                ? glyph - M_DIGIT_ZERO
                : UINT8_MAX;
    }
    Reader_ReadBytes(&payload, section.keys, sizeof(section.keys));
    const RESULT result = Reader_Result(&payload);
    Reader_Close(&payload);
    MUST(result);
    FAIL_IF(sum != expected, "Invalid YUME.NEM section checksum");
    *out = section;
    return OK;
}

static RESULT M_Validate(const HIGH_SCORE_SECTION *const section)
{
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        const HIGH_SCORE_RECORD *const record = &section->records[place];
        for (size_t letter = 0; letter < HIGH_SCORES_NAME_LENGTH; letter++) {
            FAIL_IF(
                M_NameGlyph(record->name[letter]) == 255,
                "Invalid YUME.NEM name at place %zu", place);
        }
        FAIL_IF(
            record->name[HIGH_SCORES_NAME_LENGTH] != '\0',
            "Invalid YUME.NEM name length at place %zu", place);
        FAIL_IF(
            record->score > 99999999 || record->continues > 9
                || record->leading_digit > 9,
            "Invalid YUME.NEM score at place %zu", place);
        FAIL_IF(
            record->character > 9, "Invalid YUME.NEM character at place %zu",
            place);
        FAIL_IF(
            record->stage > STAGE_ENDING && record->stage != STAGE_CLEAR,
            "Invalid YUME.NEM stage at place %zu", place);
    }
    return OK;
}

static RESULT M_ReadScores(READER *const reader, HIGH_SCORES *const out)
{
    FAIL_IF(
        Reader_Remaining(reader) != HIGH_SCORES_SECTIONS * M_SECTION_SIZE,
        "Invalid YUME.NEM size");
    HIGH_SCORES scores = {};
    for (size_t rank = 0; rank < HIGH_SCORES_SECTIONS; rank++) {
        MUST(M_ReadSection(reader, &scores.sections[rank]));
        MUST(M_Validate(&scores.sections[rank]));
    }
    *out = scores;
    return OK;
}

static void M_WriteSection(
    WRITER *const writer, const HIGH_SCORE_SECTION *const section)
{
    WRITER payload;
    Writer_OpenBuffer(&payload, &g_HeapAllocator, nullptr);
    Writer_WriteU16(&payload, 0);
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        for (size_t letter = 0; letter < HIGH_SCORES_NAME_LENGTH; letter++) {
            Writer_WriteU8(
                &payload,
                M_NameGlyph(section->records[place]
                                .name[HIGH_SCORES_NAME_LENGTH - 1 - letter]));
        }
    }
    Writer_WriteU8(&payload, section->cleared);
    Writer_WriteU8(&payload, section->reserved);
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        const HIGH_SCORE_RECORD *const record = &section->records[place];
        Writer_WriteU8(&payload, record->continues + M_DIGIT_ZERO);
        uint32_t score = record->score;
        for (size_t digit = 0; digit < 8; digit++) {
            Writer_WriteU8(&payload, score % 10 + M_DIGIT_ZERO);
            score /= 10;
        }
        Writer_WriteU8(&payload, record->leading_digit + M_DIGIT_ZERO);
    }
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        Writer_WriteU8(&payload, section->records[place].character);
    }
    for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
        const uint8_t stage = section->records[place].stage;
        Writer_WriteU8(
            &payload, stage == STAGE_CLEAR ? 48 : stage + M_DIGIT_ZERO);
    }
    Writer_WriteBytes(&payload, section->keys, sizeof(section->keys));
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&payload, &size);
    Result_Ignore(Writer_Close(&payload));
    uint16_t sum = 0;
    for (size_t i = 2; i < size; i++) {
        sum = (uint16_t)(sum + bytes[i]);
    }
    bytes[0] = (uint8_t)sum;
    bytes[1] = (uint8_t)(sum >> 8);
    uint8_t feedback = section->keys[1];
    for (int32_t i = 203; i >= 0; i--) {
        bytes[i] = (uint8_t)(bytes[i] - section->keys[0] - feedback);
        const uint8_t value = bytes[i];
        feedback = (uint8_t)((value >> 3) | (value << 5)) ^ section->keys[1];
    }
    Writer_WriteBytes(writer, bytes, size);
    Mem_Free(bytes);
}

static void M_DefaultScores(HIGH_SCORES *const scores)
{
    memset(scores, 0, sizeof(*scores));
    for (size_t rank = 0; rank < HIGH_SCORES_SECTIONS; rank++) {
        HIGH_SCORE_SECTION *const section = &scores->sections[rank];
        section->cleared = 18;
        for (size_t place = 0; place < HIGH_SCORES_PLACES; place++) {
            HIGH_SCORE_RECORD *const record = &section->records[place];
            memset(record->name, '.', HIGH_SCORES_NAME_LENGTH);
            record->score = 1000 - (uint32_t)place * 100;
            record->stage = 1;
        }
    }
}

static RESULT M_ReadSettings(READER *const reader, SETTINGS *const out)
{
    FAIL_IF(Reader_Remaining(reader) != 8, "Invalid YUME.CFG size");
    SETTINGS settings = *out;
    settings.music = Reader_ReadU8(reader);
    settings.keys = Reader_ReadU8(reader);
    settings.rank = Reader_ReadU8(reader);
    Reader_Skip(reader, 5);
    MUST(Reader_Result(reader));
    FAIL_IF(settings.music > 2, "Invalid YUME.CFG music mode");
    FAIL_IF(settings.keys > 2, "Invalid YUME.CFG key mode");
    FAIL_IF(settings.rank > DIFFICULTY_LUNATIC, "Invalid YUME.CFG rank");
    *out = settings;
    return OK;
}

RESULT Saves_SaveScores(VFS *const user_files, const HIGH_SCORES *const scores)
{
    for (size_t rank = 0; rank < HIGH_SCORES_SECTIONS; rank++) {
        MUST(M_Validate(&scores->sections[rank]));
    }
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    for (size_t rank = 0; rank < HIGH_SCORES_SECTIONS; rank++) {
        M_WriteSection(&writer, &scores->sections[rank]);
    }
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    const RESULT result = Vfs_Write(user_files, "YUME.NEM", bytes, size);
    Mem_Free(bytes);
    return result;
}

RESULT Saves_LoadScores(
    VFS *const original_files, VFS *const user_files, HIGH_SCORES *const out)
{
    const bool user_exists = Vfs_Exists(user_files, "YUME.NEM");
    HIGH_SCORES scores;
    if (user_exists
        || (!Vfs_Exists(user_files, "config.ini")
            && Vfs_Exists(original_files, "YUME.NEM"))) {
        READER reader;
        MUST(Vfs_Open(
            user_exists ? user_files : original_files, "YUME.NEM", VFS_STREAM,
            &reader));
        const RESULT result = M_ReadScores(&reader, &scores);
        Reader_Close(&reader);
        MUST(result);
    } else {
        M_DefaultScores(&scores);
    }
    if (!user_exists) {
        MUST(Saves_SaveScores(user_files, &scores));
    }
    *out = scores;
    return OK;
}

bool Saves_CharactersUnlocked(const HIGH_SCORES *const scores)
{
    for (size_t rank = 0; rank < HIGH_SCORES_SECTIONS; rank++) {
        if (scores->sections[rank].cleared == 99) {
            return true;
        }
    }
    return false;
}

void Saves_PrepareSection(
    HIGH_SCORE_SECTION *const section, uint32_t *const seed,
    const uint8_t stage, const uint8_t credits)
{
    section->keys[0] = (uint8_t)MasterRng_Next(seed);
    section->keys[1] = (uint8_t)MasterRng_Next(seed);
    section->reserved = (uint8_t)MasterRng_Next(seed);
    if (stage == STAGE_CLEAR && credits == 3) {
        section->cleared = 99;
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
