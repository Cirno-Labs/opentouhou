#include "th06/saves.h"

#include "th06/game_manager.h"
#include "th06/replay.h"
#include "th06/session.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/vfs.h"
#include "shell/game.h"
#include "stg/replay_files.h"

#include <stdio.h>
#include <string.h>

#define M_HEADER_SIZE 0x14
#define M_VERSION 0x10
#define M_TH6K_MAGIC 0x4b364854
#define M_CLEAR_MAGIC 0x44524c43
#define M_SPELL_CARD_MAGIC 0x4b544143
#define M_PRACTICE_MAGIC 0x52435350
#define M_CHUNK_HEADER_SIZE 12
#define M_TH6K_SIZE 12
#define M_HIGH_SCORE_SIZE 0x1c
#define M_CLEAR_SIZE 0x18
#define M_SPELL_CARD_SIZE 0x40
#define M_PRACTICE_SIZE 0x14
#define M_PRACTICE_COUNT                                                       \
    (SCORE_SHOT_COUNT * SCORE_STAGE_COUNT * SCORE_PRACTICE_DIFFICULTY_COUNT)
#define M_MAX_ATTEMPTS 9999
#define M_SCORE_PATH "score.dat"
#define M_REPLAY_DIR "replay"
#define M_PENDING_COUNT 2

// Walks the chunks of a score file as the original's loaders do.
typedef struct {
    const SCORE_FILE *file;
    int32_t position;
    int32_t left;
    uint32_t magic;
    uint16_t size;
    uint8_t version;
} M_CHUNKS;

typedef struct {
    char *path; // in Shell_GetUserFiles
    uint8_t *data;
    size_t size;
} M_PENDING;

typedef struct {
    SCORE_FILE score;
    SAVED_REPLAY slots[SAVED_REPLAY_SLOT_COUNT];
    SAVED_REPLAY user[SAVED_REPLAY_USER_COUNT];
    M_PENDING pending[M_PENDING_COUNT];
    SAVES_CLOCK clock;
    // Counts the scans of the replay directory.
    int32_t scan;
    bool scan_requested;
} M_SAVES;

static M_SAVES m_Saves = {
    .clock = { .date = "01/01/00" },
};

static bool m_RefusesReplays;

static uint8_t M_RotateKey(const uint8_t key)
{
    return (uint8_t)(((key & 0xe0) >> 5) | ((key & 0x1f) << 3));
}

static READER M_ReaderAt(const SCORE_FILE *const file, const int32_t position)
{
    READER reader;
    Reader_OpenBuffer(&reader, file->data, (size_t)file->size, nullptr);
    Reader_Seek(&reader, (size_t)position);
    return reader;
}

static int32_t M_I32At(const SCORE_FILE *const file, const int32_t position)
{
    READER reader = M_ReaderAt(file, position);
    return Reader_ReadI32(&reader);
}

static M_CHUNKS M_FirstChunk(const SCORE_FILE *const file)
{
    M_CHUNKS chunks = { .file = file };
    if (file->data != nullptr) {
        chunks.position = M_I32At(file, 8);
        chunks.left = M_I32At(file, 16) - chunks.position;
    }
    return chunks;
}

// Reads the header of the chunk at the position into chunks. Returns
// false once the scan ends.
static bool M_ReadChunk(M_CHUNKS *const chunks)
{
    if (chunks->left <= 0 || chunks->position < 0
        || chunks->position > chunks->file->size - M_CHUNK_HEADER_SIZE) {
        return false;
    }
    READER reader = M_ReaderAt(chunks->file, chunks->position);
    chunks->magic = Reader_ReadU32(&reader);
    chunks->size = Reader_ReadU16(&reader);
    Reader_Skip(&reader, 2);
    chunks->version = Reader_ReadU8(&reader);
    return chunks->size != 0;
}

static void M_NextChunk(M_CHUNKS *const chunks)
{
    chunks->left -= chunks->size;
    chunks->position += chunks->size;
}

// Prepares a reader over the record of size bytes at the chunk. Returns
// false when the record reaches past the data.
static bool M_Record(
    const M_CHUNKS *const chunks, const int32_t size, READER *const out)
{
    if (chunks->position > chunks->file->size - size) {
        return false;
    }
    *out = M_ReaderAt(chunks->file, chunks->position);
    return true;
}

static void M_ReadHeader(READER *const reader, SCORE_RECORD_HEADER *const out)
{
    out->magic = Reader_ReadU32(reader);
    out->size = Reader_ReadU16(reader);
    out->size2 = Reader_ReadU16(reader);
    out->version = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->reserved, sizeof(out->reserved));
}

static void M_ReadHighScore(READER *const reader, HIGH_SCORE *const out)
{
    out->magic = Reader_ReadU32(reader);
    Reader_Skip(reader, 5);
    out->is_new = Reader_ReadU8(reader) != 0;
    Reader_ReadBytes(reader, out->reserved, sizeof(out->reserved));
    out->score = Reader_ReadU32(reader);
    out->shot = Reader_ReadU8(reader);
    out->difficulty = Reader_ReadU8(reader);
    out->stage = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->name, sizeof(out->name));
}

static uint16_t M_U16At(const SCORE_FILE *const file, const int32_t position)
{
    READER reader = M_ReaderAt(file, position);
    return Reader_ReadU16(&reader);
}

// Returns whether the original's search finds a TH6K chunk. After each
// chunk it subtracts the size of the chunk it moves to, not the size of the
// chunk it leaves.
static bool M_HasTh6k(const SCORE_FILE *const file)
{
    int32_t position = M_I32At(file, 8);
    int32_t left = M_I32At(file, 16) - position;
    while (left > 0) {
        if (position < 0 || position > file->size - M_CHUNK_HEADER_SIZE) {
            return false;
        }
        READER reader = M_ReaderAt(file, position);
        if (Reader_ReadU32(&reader) == M_TH6K_MAGIC) {
            break;
        }
        const uint16_t size = Reader_ReadU16(&reader);
        if (size == 0) {
            return false;
        }
        position += size;
        if (position > file->size - M_CHUNK_HEADER_SIZE) {
            return false;
        }
        left -= M_U16At(file, position + 4);
    }
    return left > 0;
}

static RESULT M_Decrypt(SCORE_FILE *const file)
{
    uint8_t *const data = file->data;
    uint8_t key = 0;
    uint16_t checksum = 0;
    for (int32_t i = 2; i < file->size; i++) {
        key = M_RotateKey((uint8_t)(key + data[i - 1]));
        data[i] ^= key;
        if (i >= 4) {
            checksum = (uint16_t)(checksum + data[i]);
        }
    }
    READER reader = M_ReaderAt(file, 2);
    FAIL_IF(
        Reader_ReadU16(&reader) != checksum,
        "score file checksum does not match");
    const int32_t data_offset = M_I32At(file, 8);
    const int32_t file_size = M_I32At(file, 16);
    FAIL_IF(
        data_offset < 0 || file_size < 0 || file_size > file->size,
        "score file offsets reach past its data");
    FAIL_IF(!M_HasTh6k(file), "score file has no TH6K chunk");
    return OK;
}

RESULT Saves_ReadScoreFile(READER *const reader, SCORE_FILE *const out)
{
    *out = (SCORE_FILE) {};
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(size < M_HEADER_SIZE, "score file is shorter than its header");
    FAIL_IF(size > INT32_MAX, "score file is too large");
    SCORE_FILE file = {
        .data = Reader_ReadAlloc(reader, size, &g_HeapAllocator),
        .size = (int32_t)size,
    };
    MUST(Reader_Result(reader));
    const RESULT result = M_Decrypt(&file);
    if (!IS_OK(result)) {
        Saves_FreeScoreFile(&file);
        return result;
    }
    *out = file;
    return OK;
}

void Saves_FreeScoreFile(SCORE_FILE *const file)
{
    if (file->data != nullptr) {
        Allocator_Free(&g_HeapAllocator, file->data, (size_t)file->size);
    }
    *file = (SCORE_FILE) {};
}

void Saves_InitScoreList(SCORE_LIST *const list, const int32_t difficulty)
{
    *list = (SCORE_LIST) {};
    for (int32_t i = 0; i < SCORE_LIST_SIZE; i++) {
        HIGH_SCORE entry = {
            .magic = HIGH_SCORE_DEFAULT_MAGIC,
            .score = (uint32_t)(1000000 - i * 100000),
            .difficulty = (uint8_t)difficulty,
            .stage = 1,
        };
        memcpy(entry.name, "Nanashi ", sizeof(entry.name));
        Saves_InsertScore(list, &entry);
    }
}

int32_t Saves_InsertScore(SCORE_LIST *const list, const HIGH_SCORE *const entry)
{
    int32_t rank = 0;
    while (rank < list->count && list->entries[rank].score > entry->score) {
        rank++;
    }
    if (rank >= SCORE_LIST_SIZE) {
        return rank;
    }
    const int32_t moved =
        (list->count < SCORE_LIST_SIZE ? list->count : SCORE_LIST_SIZE - 1)
        - rank;
    memmove(
        &list->entries[rank + 1], &list->entries[rank],
        (size_t)moved * sizeof(HIGH_SCORE));
    list->entries[rank] = *entry;
    if (list->count < SCORE_LIST_SIZE) {
        list->count++;
    }
    return rank;
}

void Saves_LoadHighScores(
    const SCORE_FILE *const file, SCORE_LIST *const list, const int32_t shot,
    const int32_t difficulty)
{
    for (M_CHUNKS chunks = M_FirstChunk(file); M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (chunks.magic != HIGH_SCORE_MAGIC || chunks.version != M_VERSION) {
            continue;
        }
        if (!M_Record(&chunks, M_HIGH_SCORE_SIZE, &reader)) {
            break;
        }
        HIGH_SCORE entry;
        M_ReadHighScore(&reader, &entry);
        if (entry.shot == shot && entry.difficulty == difficulty) {
            Saves_InsertScore(list, &entry);
        }
    }
}

uint32_t Saves_GetHighScore(
    const SCORE_FILE *const file, const int32_t shot, const int32_t difficulty)
{
    SCORE_LIST list = {};
    Saves_LoadHighScores(file, &list, shot, difficulty);
    return list.count != 0 && list.entries[0].score > SCORE_DEFAULT_HIGH_SCORE
        ? list.entries[0].score
        : SCORE_DEFAULT_HIGH_SCORE;
}

void Saves_LoadSpellCards(
    const SCORE_FILE *const file, SPELL_CARD_RECORD cards[SPELL_CARD_COUNT])
{
    for (M_CHUNKS chunks = M_FirstChunk(file); M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (chunks.magic != M_SPELL_CARD_MAGIC || chunks.version != M_VERSION) {
            continue;
        }
        if (!M_Record(&chunks, M_SPELL_CARD_SIZE, &reader)) {
            break;
        }
        SPELL_CARD_RECORD card = {};
        M_ReadHeader(&reader, &card.header);
        card.bonus = Reader_ReadI32(&reader);
        card.index = Reader_ReadU16(&reader);
        card.checksum = Reader_ReadU8(&reader);
        Reader_ReadBytes(&reader, card.history, sizeof(card.history));
        Reader_ReadBytes(&reader, card.name_bytes, sizeof(card.name_bytes));
        card.attempts = Reader_ReadU16(&reader);
        card.captures = Reader_ReadU16(&reader);
        if (card.index >= SPELL_CARD_COUNT) {
            break;
        }
        const uint8_t *const end =
            memchr(card.name_bytes, 0, sizeof(card.name_bytes));
        const size_t length = end != nullptr //
            ? (size_t)(end - card.name_bytes)
            : sizeof(card.name_bytes);
        char *name;
        if (Result_Ignore(
                Cp932_Decode((const char *)card.name_bytes, length, &name))) {
            memcpy(card.name, name, strlen(name) + 1);
            Mem_Free(name);
        }
        cards[card.index] = card;
    }
}

void Saves_LoadClears(
    const SCORE_FILE *const file, CLEAR_RECORD clears[SCORE_SHOT_COUNT])
{
    for (int32_t i = 0; i < SCORE_SHOT_COUNT; i++) {
        clears[i] = (CLEAR_RECORD) {
            .header = {
                .magic = M_CLEAR_MAGIC,
                .size = M_CLEAR_SIZE,
                .size2 = M_CLEAR_SIZE,
                .version = M_VERSION,
            },
            .without_continues = { 1, 1, 1, 1, 1 },
            .with_continues = { 1, 1, 1, 1, 1 },
            .shot = (uint8_t)i,
        };
    }
    for (M_CHUNKS chunks = M_FirstChunk(file); M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (chunks.magic != M_CLEAR_MAGIC || chunks.version != M_VERSION) {
            continue;
        }
        if (!M_Record(&chunks, M_CLEAR_SIZE, &reader)) {
            break;
        }
        CLEAR_RECORD clear;
        M_ReadHeader(&reader, &clear.header);
        Reader_ReadBytes(
            &reader, clear.without_continues, sizeof(clear.without_continues));
        Reader_ReadBytes(
            &reader, clear.with_continues, sizeof(clear.with_continues));
        clear.shot = Reader_ReadU8(&reader);
        clear.reserved = Reader_ReadU8(&reader);
        if (clear.shot >= SCORE_SHOT_COUNT) {
            break;
        }
        clears[clear.shot] = clear;
    }
}

void Saves_LoadPractice(
    const SCORE_FILE *const file,
    PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                            [SCORE_PRACTICE_DIFFICULTY_COUNT])
{
    PRACTICE_RECORD *const flat = &practice[0][0][0];
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        for (int32_t stage = 0; stage < SCORE_STAGE_COUNT; stage++) {
            for (int32_t difficulty = 0;
                 difficulty < SCORE_PRACTICE_DIFFICULTY_COUNT; difficulty++) {
                practice[shot][stage][difficulty] = (PRACTICE_RECORD) {
                    .header = {
                        .magic = M_PRACTICE_MAGIC,
                        .size = M_PRACTICE_SIZE,
                        .size2 = M_PRACTICE_SIZE,
                        .version = M_VERSION,
                    },
                    .shot = (uint8_t)shot,
                    .difficulty = (uint8_t)difficulty,
                    .stage = (uint8_t)stage,
                };
            }
        }
    }
    for (M_CHUNKS chunks = M_FirstChunk(file); M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (chunks.magic != M_PRACTICE_MAGIC || chunks.version != M_VERSION) {
            continue;
        }
        if (!M_Record(&chunks, M_PRACTICE_SIZE, &reader)) {
            break;
        }
        PRACTICE_RECORD record;
        M_ReadHeader(&reader, &record.header);
        record.score = Reader_ReadU32(&reader);
        record.shot = Reader_ReadU8(&reader);
        record.difficulty = Reader_ReadU8(&reader);
        record.stage = Reader_ReadU8(&reader);
        record.reserved = Reader_ReadU8(&reader);
        if (record.shot >= 4 || record.difficulty >= DIFFICULTY_COUNT
            || record.stage >= 7) {
            break;
        }
        const int32_t index =
            record.shot * 24 + record.stage * 4 + record.difficulty;
        if (index < M_PRACTICE_COUNT) {
            flat[index] = record;
        }
    }
}

static void M_WriteHeader(
    WRITER *const writer, const uint32_t magic, const uint16_t size,
    const uint8_t reserved[3])
{
    Writer_WriteU32(writer, magic);
    Writer_WriteU16(writer, size);
    Writer_WriteU16(writer, size);
    Writer_WriteU8(writer, M_VERSION);
    Writer_WriteBytes(writer, reserved, 3);
}

static void M_WriteHighScore(
    WRITER *const writer, const HIGH_SCORE *const entry, const int32_t shot,
    const int32_t difficulty)
{
    Writer_WriteU32(writer, entry->magic);
    Writer_WriteU16(writer, M_HIGH_SCORE_SIZE);
    Writer_WriteU16(writer, M_HIGH_SCORE_SIZE);
    Writer_WriteU8(writer, M_VERSION);
    Writer_WriteU8(writer, 0);
    Writer_WriteBytes(writer, entry->reserved, sizeof(entry->reserved));
    Writer_WriteU32(writer, entry->score);
    Writer_WriteU8(writer, (uint8_t)shot);
    Writer_WriteU8(writer, (uint8_t)difficulty);
    Writer_WriteU8(writer, entry->stage);
    Writer_WriteBytes(writer, entry->name, sizeof(entry->name));
}

static void M_WriteChunks(
    WRITER *const writer,
    const SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SCORE_RECORDS *const records)
{
    M_WriteHeader(writer, M_TH6K_MAGIC, M_TH6K_SIZE, (const uint8_t[3]) {});
    for (int32_t difficulty = 0; difficulty < SCORE_DIFFICULTY_COUNT;
         difficulty++) {
        for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
            const SCORE_LIST *const list = &lists[difficulty][shot];
            for (int32_t i = 0; i < list->count; i++) {
                if (list->entries[i].magic == HIGH_SCORE_MAGIC) {
                    M_WriteHighScore(
                        writer, &list->entries[i], shot, difficulty);
                }
            }
        }
    }
    for (int32_t i = 0; i < SCORE_SHOT_COUNT; i++) {
        const CLEAR_RECORD *const clear = &records->clears[i];
        M_WriteHeader(
            writer, M_CLEAR_MAGIC, M_CLEAR_SIZE, clear->header.reserved);
        Writer_WriteBytes(
            writer, clear->without_continues, sizeof(clear->without_continues));
        Writer_WriteBytes(
            writer, clear->with_continues, sizeof(clear->with_continues));
        Writer_WriteU8(writer, clear->shot);
        Writer_WriteU8(writer, clear->reserved);
    }
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        const SPELL_CARD_RECORD *const card = &records->spell_cards[i];
        if (card->header.magic != M_SPELL_CARD_MAGIC) {
            continue;
        }
        M_WriteHeader(
            writer, M_SPELL_CARD_MAGIC, M_SPELL_CARD_SIZE,
            card->header.reserved);
        Writer_WriteI32(writer, card->bonus);
        Writer_WriteU16(writer, (uint16_t)i);
        Writer_WriteU8(writer, card->checksum);
        Writer_WriteBytes(writer, card->history, sizeof(card->history));
        Writer_WriteBytes(writer, card->name_bytes, sizeof(card->name_bytes));
        Writer_WriteU16(writer, card->attempts);
        Writer_WriteU16(writer, card->captures);
    }
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        for (int32_t stage = 0; stage < SCORE_STAGE_COUNT; stage++) {
            for (int32_t difficulty = 0;
                 difficulty < SCORE_PRACTICE_DIFFICULTY_COUNT; difficulty++) {
                const PRACTICE_RECORD *const record =
                    &records->practice[shot][stage][difficulty];
                if (record->score == 0) {
                    continue;
                }
                Writer_WriteU32(writer, record->header.magic);
                Writer_WriteU16(writer, record->header.size);
                Writer_WriteU16(writer, record->header.size2);
                Writer_WriteU8(writer, record->header.version);
                Writer_WriteBytes(
                    writer, record->header.reserved,
                    sizeof(record->header.reserved));
                Writer_WriteU32(writer, record->score);
                Writer_WriteU8(writer, record->shot);
                Writer_WriteU8(writer, record->difficulty);
                Writer_WriteU8(writer, record->stage);
                Writer_WriteU8(writer, record->reserved);
            }
        }
    }
}

void Saves_WriteScoreFile(
    WRITER *const writer, const SCORE_FILE *const previous,
    const SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SCORE_RECORDS *const records, const uint8_t key, const uint8_t random)
{
    WRITER plain;
    Writer_OpenBuffer(&plain, &g_HeapAllocator, nullptr);
    Writer_WriteU8(&plain, previous->data != nullptr ? previous->data[0] : 0);
    Writer_WriteU8(&plain, key);
    Writer_WriteU16(&plain, 0);
    Writer_WriteU16(&plain, M_VERSION);
    Writer_WriteU8(&plain, random);
    Writer_WriteU8(&plain, previous->data != nullptr ? previous->data[7] : 0);
    Writer_WriteI32(&plain, M_HEADER_SIZE);
    Writer_WriteU32(&plain, 0);
    Writer_WriteI32(&plain, 0);
    M_WriteChunks(&plain, lists, records);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&plain, &size);
    Result_Ignore(Writer_Close(&plain));
    data[16] = (uint8_t)size;
    data[17] = (uint8_t)(size >> 8);
    data[18] = (uint8_t)(size >> 16);
    data[19] = (uint8_t)(size >> 24);
    uint16_t checksum = 0;
    for (size_t i = 4; i < size; i++) {
        checksum = (uint16_t)(checksum + data[i]);
    }
    data[2] = (uint8_t)checksum;
    data[3] = (uint8_t)(checksum >> 8);
    uint8_t rolling = data[1];
    for (size_t i = 2; i < size; i++) {
        const uint8_t plain_byte = data[i];
        rolling = M_RotateKey(rolling);
        data[i] ^= rolling;
        rolling = (uint8_t)(rolling + plain_byte);
    }
    Writer_WriteBytes(writer, data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
}

static SPELL_CARD_RECORD *M_Card(const int32_t index)
{
    ASSERT(index >= 0 && index < SPELL_CARD_COUNT);
    return &g_GameManager.records.spell_cards[index];
}

static void M_StoreName(SPELL_CARD_RECORD *const card, const char *const name)
{
    char *bytes;
    if (!Result_Ignore(Cp932_Encode(name, strlen(name), &bytes))) {
        bytes = Str_Dup("");
    }
    size_t length = strlen(bytes);
    if (length > sizeof(card->name_bytes) - 1) {
        length = sizeof(card->name_bytes) - 1;
    }
    memcpy(card->name_bytes, bytes, length);
    card->name_bytes[length] = 0;
    Mem_Free(bytes);
    char *decoded;
    if (Result_Ignore(
            Cp932_Decode((const char *)card->name_bytes, length, &decoded))) {
        memcpy(card->name, decoded, strlen(decoded) + 1);
        Mem_Free(decoded);
    } else {
        card->name[0] = '\0';
    }
}

void Saves_AddSpellCardAttempt(
    const int32_t index, const char *const name, const int32_t bonus)
{
    SPELL_CARD_RECORD *const card = M_Card(index);
    M_StoreName(card, name);
    uint8_t sum = 0;
    for (size_t i = 0; card->name_bytes[i] != 0; i++) {
        sum = (uint8_t)(sum + card->name_bytes[i]);
    }
    if (card->checksum != sum) {
        card->captures = 0;
        card->attempts = 0;
        card->checksum = sum;
    }
    card->bonus = bonus;
    if (card->attempts < M_MAX_ATTEMPTS) {
        card->attempts++;
    }
}

void Saves_AddSpellCardCapture(const int32_t index, const int32_t shot_type)
{
    SPELL_CARD_RECORD *const card = M_Card(index);
    card->captures++;
    for (int32_t i = 4; i > 0; i--) {
        card->history[i] = card->history[i - 1];
    }
    card->history[0] = (uint8_t)shot_type;
}

void Saves_LoadGameRecords(
    uint32_t *const high_score, SPELL_CARD_RECORD spell_cards[SPELL_CARD_COUNT],
    CLEAR_RECORD clears[SCORE_SHOT_COUNT],
    PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                            [SCORE_PRACTICE_DIFFICULTY_COUNT],
    const int32_t shot, const int32_t difficulty)
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    *high_score = Saves_GetHighScore(file, shot, difficulty);
    Saves_LoadSpellCards(file, spell_cards);
    Saves_LoadClears(file, clears);
    Saves_LoadPractice(file, practice);
}

void Saves_LoadTitleRecords(
    CLEAR_RECORD clears[SCORE_SHOT_COUNT],
    PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                            [SCORE_PRACTICE_DIFFICULTY_COUNT])
{
    const SCORE_FILE *const file = Saves_GetScoreFile();
    Saves_LoadClears(file, clears);
    Saves_LoadPractice(file, practice);
}

static void M_FreePending(M_PENDING *const pending)
{
    Mem_Free(pending->path);
    if (pending->data != nullptr) {
        Allocator_Free(&g_HeapAllocator, pending->data, pending->size);
    }
    *pending = (M_PENDING) {};
}

static void M_Queue(char *const path, uint8_t *const data, const size_t size)
{
    M_PENDING *target = nullptr;
    for (int32_t i = 0; i < M_PENDING_COUNT; i++) {
        M_PENDING *const pending = &m_Saves.pending[i];
        if (pending->path != nullptr && strcmp(pending->path, path) == 0) {
            target = pending;
            break;
        }
        if (pending->path == nullptr && target == nullptr) {
            target = pending;
        }
    }
    if (target == nullptr) {
        LOG_WARNING("Dropped the save of %s", path);
        Mem_Free(path);
        Allocator_Free(&g_HeapAllocator, data, size);
        return;
    }
    M_FreePending(target);
    *target = (M_PENDING) { path, data, size };
}

// Reads the replay of size bytes of data into out, and keeps the bytes for
// playback when the replay is valid.
static void M_ReadReplay(
    const uint8_t *const data, const size_t size, const char *const name,
    const char *const label, SAVED_REPLAY *const out)
{
    *out = (SAVED_REPLAY) {};
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    REPLAY_FILE *file = nullptr;
    if (!Result_Ignore(Replay_Read(&reader, &file))) {
        return;
    }
    char *bytes;
    if (strlen(name) < sizeof(out->path)
        && Result_Ignore(
            Cp932_Encode(file->name, strlen(file->name), &bytes))) {
        out->valid = true;
        memcpy(out->path, name, strlen(name) + 1);
        memcpy(out->label, label, strlen(label) + 1);
        memcpy(out->name, bytes, strlen(bytes) + 1);
        Replay_Summarize(file, &out->summary);
        ReplayFiles_Add(name, Mem_Dup(data, size), size);
        Mem_Free(bytes);
    }
    Replay_Free(file);
}

static void M_SlotLabel(const int32_t slot, char label[8])
{
    snprintf(label, 8, "No.%.2d", slot + 1);
}

static void M_ReadFile(
    const char *const name, const char *const label, SAVED_REPLAY *const out)
{
    *out = (SAVED_REPLAY) {};
    VFS *const files = Shell_GetUserFiles();
    READER reader;
    if (Vfs_Exists(files, name)
        && Result_Log(
            Vfs_Open(files, name, VFS_IN_MEMORY, &reader), LOG_LEVEL_WARNING)) {
        const size_t size = Reader_Remaining(&reader);
        uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
        if (Result_Log(Reader_Result(&reader), LOG_LEVEL_WARNING)) {
            M_ReadReplay(data, size, name, label, out);
        }
        if (data != nullptr) {
            Allocator_Free(&g_HeapAllocator, data, size);
        }
        Reader_Close(&reader);
    }
}

// Returns whether name matches th6_ud????.rpy, ignoring the case of ASCII
// letters as Windows does.
static bool M_IsUserReplay(const char *const name)
{
    const char *const pattern = "th6_ud????.rpy";
    if (strlen(name) != strlen(pattern)) {
        return false;
    }
    for (size_t i = 0; pattern[i] != 0; i++) {
        const char c = name[i] >= 'A' && name[i] <= 'Z'
            ? (char)(name[i] - 'A' + 'a')
            : name[i];
        if (pattern[i] != '?' && c != pattern[i]) {
            return false;
        }
    }
    return true;
}

static void M_ReadUserReplay(void *const user, const char *const name)
{
    int32_t *const found = user;
    if (*found >= SAVED_REPLAY_USER_COUNT || !M_IsUserReplay(name)) {
        return;
    }
    char *const path = Str_Format(M_REPLAY_DIR "/%s", name);
    M_ReadFile(path, "User ", &m_Saves.user[*found]);
    Mem_Free(path);
    (*found)++;
}

static void M_ReadUserReplays(void)
{
    int32_t found = 0;
    Vfs_List(Shell_GetUserFiles(), M_REPLAY_DIR, M_ReadUserReplay, &found);
}

// Forgets the replays read before, then reads the numbered slots and the
// user replays of the replay directory.
static void M_ScanReplays(void)
{
    SAVED_REPLAY *const lists[] = { m_Saves.slots, m_Saves.user };
    const int32_t counts[] = {
        SAVED_REPLAY_SLOT_COUNT,
        SAVED_REPLAY_USER_COUNT,
    };
    for (int32_t list = 0; list < 2; list++) {
        for (int32_t i = 0; i < counts[list]; i++) {
            if (lists[list][i].valid) {
                ReplayFiles_Remove(lists[list][i].path);
            }
            lists[list][i] = (SAVED_REPLAY) {};
        }
    }
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        char *const name = Saves_GetSlotPath(i);
        char label[8];
        M_SlotLabel(i, label);
        M_ReadFile(name, label, &m_Saves.slots[i]);
        Mem_Free(name);
    }
    M_ReadUserReplays();
    m_Saves.scan++;
}

static void M_LoadScore(READER *const reader)
{
    Saves_FreeScoreFile(&m_Saves.score);
    Result_Log(Saves_ReadScoreFile(reader, &m_Saves.score), LOG_LEVEL_INFO);
}

void Saves_Load(void)
{
    Saves_Free();
    VFS *const files = Shell_GetUserFiles();
    READER reader;
    if (Vfs_Exists(files, M_SCORE_PATH)
        && Result_Log(
            Vfs_Open(files, M_SCORE_PATH, VFS_IN_MEMORY, &reader),
            LOG_LEVEL_WARNING)) {
        M_LoadScore(&reader);
        Reader_Close(&reader);
    }
    M_ScanReplays();
}

static RESULT M_Write(const M_PENDING *const pending)
{
    return Vfs_Write(
        Shell_GetUserFiles(), pending->path, pending->data, pending->size);
}

RESULT Saves_Write(void)
{
    RESULT first = OK;
    for (int32_t i = 0; i < M_PENDING_COUNT; i++) {
        M_PENDING *const pending = &m_Saves.pending[i];
        if (pending->path == nullptr) {
            continue;
        }
        const RESULT result = M_Write(pending);
        if (IS_OK(first)) {
            first = result;
        } else {
            Result_Log(result, LOG_LEVEL_WARNING);
        }
        M_FreePending(pending);
    }
    return first;
}

void Saves_Free(void)
{
    for (int32_t i = 0; i < M_PENDING_COUNT; i++) {
        M_FreePending(&m_Saves.pending[i]);
    }
    Saves_FreeScoreFile(&m_Saves.score);
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        if (m_Saves.slots[i].valid) {
            ReplayFiles_Remove(m_Saves.slots[i].path);
        }
    }
    for (int32_t i = 0; i < SAVED_REPLAY_USER_COUNT; i++) {
        if (m_Saves.user[i].valid) {
            ReplayFiles_Remove(m_Saves.user[i].path);
        }
    }
    m_Saves.scan_requested = false;
    memset(m_Saves.slots, 0, sizeof(m_Saves.slots));
    memset(m_Saves.user, 0, sizeof(m_Saves.user));
}

void Saves_SetDate(const char *const date)
{
    snprintf(m_Saves.clock.date, sizeof(m_Saves.clock.date), "%s", date);
}

void Saves_CountFrames(const float tick_rate)
{
    if (!g_GameManager.mode.playing) {
        return;
    }
    // The original divides 60 by its game speed, which is 1 at full speed.
    const float target = 60.0f;
    SAVES_CLOCK *const clock = &m_Saves.clock;
    clock->expected_frames += target;
    if (target * 0.9f < tick_rate) {
        clock->achieved_frames += target;
    } else if (target * 0.7f < tick_rate) {
        clock->achieved_frames += target * 0.8f;
    } else if (target * 0.5f < tick_rate) {
        clock->achieved_frames += target * 0.6f;
    } else {
        clock->achieved_frames += target * 0.5f;
    }
}

void Saves_ResetFrames(void)
{
    m_Saves.clock.achieved_frames = 0.0f;
    m_Saves.clock.expected_frames = 0.0f;
}

void Saves_RequestReplayScan(void)
{
    m_Saves.scan_requested = true;
}

void Saves_ScanReplays(void)
{
    if (m_Saves.scan_requested) {
        m_Saves.scan_requested = false;
        M_ScanReplays();
    }
}

int32_t Saves_GetReplayScan(void)
{
    return m_Saves.scan;
}

int32_t Saves_ListReplays(SAVED_REPLAY out[SAVED_REPLAY_COUNT])
{
    int32_t count = 0;
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        if (m_Saves.slots[i].valid) {
            out[count++] = m_Saves.slots[i];
        }
    }
    for (int32_t i = 0; i < SAVED_REPLAY_USER_COUNT; i++) {
        if (m_Saves.user[i].valid) {
            out[count++] = m_Saves.user[i];
        }
    }
    return count;
}

const SCORE_FILE *Saves_GetScoreFile(void)
{
    return &m_Saves.score;
}

void Saves_PutScoreFile(uint8_t *const data, const size_t size)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    M_LoadScore(&reader);
    M_Queue(Str_Dup(M_SCORE_PATH), data, size);
}

const SAVED_REPLAY *Saves_GetSlot(const int32_t slot)
{
    return &m_Saves.slots[slot];
}

static int32_t M_FindSlot(const char *const path)
{
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        char *const slot_path = Saves_GetSlotPath(i);
        const bool found = strcmp(slot_path, path) == 0;
        Mem_Free(slot_path);
        if (found) {
            return i;
        }
    }
    return -1;
}

void Saves_PutReplayFile(
    const char *const path, uint8_t *const data, const size_t size)
{
    const int32_t slot = M_FindSlot(path);
    ASSERT(slot >= 0);
    SAVED_REPLAY *const saved = &m_Saves.slots[slot];
    if (saved->valid) {
        ReplayFiles_Remove(saved->path);
    }
    char label[8];
    M_SlotLabel(slot, label);
    M_ReadReplay(data, size, path, label, saved);
    M_Queue(Str_Dup(path), data, size);
}

char *Saves_GetSlotPath(const int32_t slot)
{
    return Str_Format(M_REPLAY_DIR "/th6_%.2d.rpy", slot + 1);
}

const SAVES_CLOCK *Saves_GetClock(void)
{
    return &m_Saves.clock;
}

bool Saves_RefusesReplays(void)
{
    return m_RefusesReplays;
}

void Saves_RefuseReplays(const bool refuse)
{
    m_RefusesReplays = refuse;
}
