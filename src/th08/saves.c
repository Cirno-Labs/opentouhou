#include "th08/saves.h"

#include "th08/replay.h"
#include "th08/session.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <stdio.h>
#include <string.h>

#define M_HEADER_SIZE 0x1c
#define M_FILE_VERSION 1
#define M_VERSION 1
#define M_HIGH_SCORE_VERSION 4
#define M_SPELL_CARD_VERSION 3
#define M_CLEAR_VERSION 4
#define M_PRACTICE_VERSION 2
#define M_PLAY_STATS_VERSION 2
// LoadScoreDat unpacks the chunks into a block of this size.
#define M_MAX_DATA_SIZE 0xa0000
#define M_TH8K_MAGIC 0x4b384854
#define M_CLEAR_MAGIC 0x44524c43
#define M_PRACTICE_MAGIC 0x52435350
#define M_LAST_NAME_MAGIC 0x4d4e534c
#define M_LAST_SPELLS_MAGIC 0x50534c46
#define M_PLAY_STATS_MAGIC 0x54534c50
#define M_GAME_VERSION_MAGIC 0x4d535256
#define M_CHUNK_HEADER_SIZE 12
#define M_HIGH_SCORE_SIZE 0x168
#define M_SPELL_CARD_SIZE 0x22c
#define M_CLEAR_SIZE 0x24
#define M_PRACTICE_SIZE 0x178
#define M_LAST_NAME_SIZE 0x18
#define M_LAST_SPELLS_SIZE 0x20
#define M_PLAY_STATS_SIZE 0x228
#define M_GAME_VERSION_SIZE 0x1c
// The size and checksum of the 1.00d executable, which its version file
// lists and the original checks in the game version chunk.
#define M_EXE_SIZE ((uint32_t)840704)
#define M_EXE_CHECKSUM ((uint32_t)0xa26861b9)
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
    char *path; // in Host_GetUserFiles
    uint8_t *data;
    size_t size;
} M_PENDING;

typedef struct {
    SCORE_FILE score;
    M_PENDING pending[M_PENDING_COUNT];
    SAVES_CLOCK clock;
    SAVED_REPLAY slots[SAVED_REPLAY_SLOT_COUNT];
    SAVED_REPLAY user[SAVED_REPLAY_USER_COUNT];
    // Counts the scans of the replay directory.
    int32_t scan;
    bool scan_requested;
} M_SAVES;

static const CRYPT_KEY m_ScoreKey = { 0x59, 0x79, 0x100, 0xc00 };

static M_SAVES m_Saves;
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
        chunks.position = M_HEADER_SIZE;
        chunks.left = M_I32At(file, 0x10) - M_HEADER_SIZE;
    }
    return chunks;
}

// Reads the header of the chunk at the position into chunks. Returns
// false once the scan ends or the header reaches past the data.
static bool M_ReadChunk(M_CHUNKS *const chunks)
{
    if (chunks->left <= 0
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

// Prepares a reader over the size bytes of the chunk when the chunk has
// magic and version. Returns false otherwise, and sets *past when the
// chunk reaches past the data.
static bool M_Record(
    const M_CHUNKS *const chunks, const uint32_t magic, const uint8_t version,
    const int32_t size, READER *const out, bool *const past)
{
    if (chunks->magic != magic || chunks->version != version) {
        return false;
    }
    if (chunks->position > chunks->file->size - size) {
        *past = true;
        return false;
    }
    *out = M_ReaderAt(chunks->file, chunks->position);
    return true;
}

static void M_ReadHeader(READER *const reader, CHUNK_HEADER *const out)
{
    out->magic = Reader_ReadU32(reader);
    out->size = Reader_ReadU16(reader);
    out->size2 = Reader_ReadU16(reader);
    out->version = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->reserved, sizeof(out->reserved));
}

static void M_WriteHeader(
    WRITER *const writer, const CHUNK_HEADER *const header)
{
    Writer_WriteU32(writer, header->magic);
    Writer_WriteU16(writer, header->size);
    Writer_WriteU16(writer, header->size2);
    Writer_WriteU8(writer, header->version);
    Writer_WriteBytes(writer, header->reserved, sizeof(header->reserved));
}

// Sets the magic, sizes and version that the original sets before it
// copies a chunk.
static CHUNK_HEADER M_Header(
    const CHUNK_HEADER *const header, const uint32_t magic, const uint16_t size,
    const uint8_t version)
{
    CHUNK_HEADER out = *header;
    out.magic = magic;
    out.size = size;
    out.size2 = size;
    out.version = version;
    return out;
}

static void M_ReadU32s(
    READER *const reader, uint32_t *const out, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        out[i] = Reader_ReadU32(reader);
    }
}

static void M_WriteU32s(
    WRITER *const writer, const uint32_t *const values, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Writer_WriteU32(writer, values[i]);
    }
}

static void M_ReadHighScore(READER *const reader, HIGH_SCORE *const out)
{
    out->magic = Reader_ReadU32(reader);
    Reader_Skip(reader, 5);
    out->is_new = Reader_ReadU8(reader) != 0;
    Reader_ReadBytes(reader, out->reserved, sizeof(out->reserved));
    out->score = Reader_ReadU32(reader);
    out->slowdown = Reader_ReadF32(reader);
    out->shot = Reader_ReadU8(reader);
    out->difficulty = Reader_ReadU8(reader);
    out->stage = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->name, sizeof(out->name));
    Reader_ReadBytes(reader, out->date, sizeof(out->date));
    out->continues_used = Reader_ReadU8(reader);
    out->reserved_27 = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->config, sizeof(out->config));
    out->play_frames = Reader_ReadI32(reader);
    out->point_items = Reader_ReadI32(reader);
    Reader_ReadBytes(reader, out->reserved_6c, sizeof(out->reserved_6c));
    out->misses = Reader_ReadI32(reader);
    out->bombs = Reader_ReadI32(reader);
    out->last_spells = Reader_ReadI32(reader);
    out->pauses = Reader_ReadI32(reader);
    out->time_orbs = Reader_ReadI32(reader);
    out->human_rate = Reader_ReadI32(reader);
    Reader_ReadBytes(reader, out->spell_cards, sizeof(out->spell_cards));
    out->is_default = Reader_ReadU8(reader);
    out->reserved_167 = Reader_ReadU8(reader);
}

static void M_Decrypt(uint8_t *const data, const int32_t size)
{
    uint8_t key = 0;
    for (int32_t i = 2; i < size; i++) {
        key = M_RotateKey((uint8_t)(key + data[i - 1]));
        data[i] ^= key;
    }
}

static uint16_t M_Checksum(const uint8_t *const data, const int32_t size)
{
    uint16_t checksum = 0;
    for (int32_t i = 4; i < size; i++) {
        checksum = (uint16_t)(checksum + data[i]);
    }
    return checksum;
}

// Returns whether every chunk lies in the data with a size, and a TH8K
// chunk of version 1 is among them, as the original's check after
// unpacking finds.
static bool M_HasValidChunks(const SCORE_FILE *const file)
{
    bool found = false;
    M_CHUNKS chunks = M_FirstChunk(file);
    while (chunks.left > 0) {
        if (!M_ReadChunk(&chunks)) {
            return false;
        }
        if (chunks.magic == M_TH8K_MAGIC) {
            found = chunks.version == M_VERSION;
        }
        M_NextChunk(&chunks);
    }
    return found;
}

RESULT Saves_LoadScoreFile(READER *const reader, SCORE_FILE *const out)
{
    *out = (SCORE_FILE) {};
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(size < M_HEADER_SIZE, "score file is shorter than its header");
    FAIL_IF(size > INT32_MAX, "score file is too large");
    uint8_t *const sealed = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    MUST(Reader_Result(reader));
    uint8_t *const raw = Allocator_Alloc(&g_HeapAllocator, size);
    Crypt_Decrypt(sealed, size, &m_ScoreKey, raw);
    Allocator_Free(&g_HeapAllocator, sealed, size);
    M_Decrypt(raw, (int32_t)size);
    const SCORE_FILE packed = { raw, (int32_t)size };
    READER fields = M_ReaderAt(&packed, 2);
    const uint16_t checksum = Reader_ReadU16(&fields);
    const uint16_t version = Reader_ReadU16(&fields);
    Reader_Skip(&fields, 2);
    const int32_t data_offset = Reader_ReadI32(&fields);
    Reader_Skip(&fields, 8);
    const int32_t data_size = Reader_ReadI32(&fields);
    const int32_t packed_size = Reader_ReadI32(&fields);
    RESULT result = OK;
    if (checksum != M_Checksum(raw, (int32_t)size)) {
        result = FAIL("score file checksum does not match");
    } else if (data_offset != M_HEADER_SIZE) {
        result = FAIL("score file header size does not match");
    } else if (version != M_FILE_VERSION) {
        result = FAIL("unsupported score file version 0x%x", version);
    } else if (
        data_size < 0 || data_size > M_MAX_DATA_SIZE || packed_size < 0
        || (size_t)packed_size > size - M_HEADER_SIZE) {
        result = FAIL("score file sizes reach past its data");
    }
    SCORE_FILE file = {};
    if (IS_OK(result)) {
        file.size = M_HEADER_SIZE + data_size;
        file.data = Allocator_Alloc(&g_HeapAllocator, (size_t)file.size);
        memcpy(file.data, raw, M_HEADER_SIZE);
        READER input;
        Reader_OpenBuffer(
            &input, raw + M_HEADER_SIZE, (size_t)packed_size, nullptr);
        size_t decoded;
        result = Lzss_Decode(
            &input, file.data + M_HEADER_SIZE, (size_t)data_size, &decoded,
            nullptr);
        Reader_Close(&input);
        if (IS_OK(result) && decoded != (size_t)data_size) {
            result = FAIL("score file data is truncated");
        }
        if (IS_OK(result) && !M_HasValidChunks(&file)) {
            result = FAIL("score file has an invalid chunk or no TH8K chunk");
        }
    }
    Allocator_Free(&g_HeapAllocator, raw, size);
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

void Saves_ResetHighScores(
    HIGH_SCORE_LIST *const list, const int32_t difficulty)
{
    memset(list, 0, sizeof(*list));
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        HIGH_SCORE entry = {
            .magic = HIGH_SCORE_DEFAULT_MAGIC,
            .score = (uint32_t)(100000 - i * 10000),
            .difficulty = (uint8_t)difficulty,
            .is_default = 1,
        };
        memcpy(entry.name, "--------", sizeof(entry.name));
        memcpy(entry.date, "--/--", sizeof(entry.date));
        Saves_InsertHighScore(list, &entry);
    }
}

int32_t Saves_InsertHighScore(
    HIGH_SCORE_LIST *const list, const HIGH_SCORE *const entry)
{
    int32_t place = 0;
    while (place < list->count && list->entries[place].score > entry->score) {
        place++;
    }
    if (place >= HIGH_SCORE_LIST_SIZE) {
        return place;
    }
    const int32_t last = HIGH_SCORE_LIST_SIZE - 1;
    const int32_t moved =
        (list->count < HIGH_SCORE_LIST_SIZE ? list->count : last) - place;
    memmove(
        &list->entries[place + 1], &list->entries[place],
        (size_t)moved * sizeof(HIGH_SCORE));
    list->entries[place] = *entry;
    if (list->count < HIGH_SCORE_LIST_SIZE) {
        list->count++;
    }
    return place;
}

void Saves_LoadHighScores(
    const SCORE_FILE *const file, HIGH_SCORE_LIST *const list,
    const int32_t shot, const int32_t difficulty)
{
    bool past = false;
    for (M_CHUNKS chunks = M_FirstChunk(file); !past && M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (!M_Record(
                &chunks, HIGH_SCORE_MAGIC, M_HIGH_SCORE_VERSION,
                M_HIGH_SCORE_SIZE, &reader, &past)) {
            continue;
        }
        HIGH_SCORE entry = {};
        M_ReadHighScore(&reader, &entry);
        if (entry.shot == shot && entry.difficulty == difficulty) {
            Saves_InsertHighScore(list, &entry);
        }
    }
}

uint32_t Saves_GetHighScore(
    const SCORE_FILE *const file, const int32_t shot, const int32_t difficulty,
    uint8_t *const continues)
{
    HIGH_SCORE_LIST list = {};
    Saves_LoadHighScores(file, &list, shot, difficulty);
    *continues = list.count != 0 ? list.entries[0].continues_used : 0;
    return list.count != 0 && list.entries[0].score > SCORE_DEFAULT_HIGH_SCORE
        ? list.entries[0].score
        : SCORE_DEFAULT_HIGH_SCORE;
}

static void M_ReadSpellCard(READER *const reader, SPELL_CARD_HISTORY *const out)
{
    M_ReadHeader(reader, &out->header);
    out->index = Reader_ReadU16(reader);
    out->checksum = Reader_ReadU8(reader);
    out->difficulty = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->name, sizeof(out->name));
    Reader_ReadBytes(reader, out->comment, sizeof(out->comment));
    Reader_ReadBytes(reader, out->note, sizeof(out->note));
    Reader_ReadBytes(reader, out->note2, sizeof(out->note2));
    M_ReadU32s(reader, out->max_bonus, SCORE_SHOT_SLOT_COUNT);
    M_ReadU32s(reader, out->attempts, SCORE_SHOT_SLOT_COUNT);
    M_ReadU32s(reader, out->captures, SCORE_SHOT_SLOT_COUNT);
    M_ReadU32s(reader, out->practice_max_bonus, SCORE_SHOT_SLOT_COUNT);
    M_ReadU32s(reader, out->practice_attempts, SCORE_SHOT_SLOT_COUNT);
    M_ReadU32s(reader, out->practice_captures, SCORE_SHOT_SLOT_COUNT);
    Reader_ReadBytes(reader, out->reserved, sizeof(out->reserved));
}

void Saves_LoadSpellCards(
    const SCORE_FILE *const file, SPELL_CARD_HISTORY cards[SPELL_CARD_COUNT])
{
    bool past = false;
    for (M_CHUNKS chunks = M_FirstChunk(file); !past && M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (!M_Record(
                &chunks, SPELL_CARD_MAGIC, M_SPELL_CARD_VERSION,
                M_SPELL_CARD_SIZE, &reader, &past)) {
            continue;
        }
        SPELL_CARD_HISTORY card = {};
        M_ReadSpellCard(&reader, &card);
        if (card.index >= SPELL_CARD_COUNT) {
            break;
        }
        cards[card.index] = card;
    }
}

static void M_ReadU16s(
    READER *const reader, uint16_t *const out, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        out[i] = Reader_ReadU16(reader);
    }
}

void Saves_LoadClears(
    const SCORE_FILE *const file, CLEARS clears[SCORE_SHOT_SLOT_COUNT])
{
    for (int32_t i = 0; i < SCORE_SHOT_SLOT_COUNT; i++) {
        CLEARS *const clear = &clears[i];
        memset(clear, 0, sizeof(*clear));
        clear->header = M_Header(
            &clear->header, M_CLEAR_MAGIC, M_CLEAR_SIZE, M_CLEAR_VERSION);
        clear->shot = (uint8_t)i;
        for (int32_t k = 0; k < SCORE_DIFFICULTY_COUNT; k++) {
            clear->no_continues[k] = 1;
            clear->with_continues[k] = 1;
        }
    }
    bool past = false;
    for (M_CHUNKS chunks = M_FirstChunk(file); !past && M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (!M_Record(
                &chunks, M_CLEAR_MAGIC, M_CLEAR_VERSION, M_CLEAR_SIZE, &reader,
                &past)) {
            continue;
        }
        CLEARS clear = {};
        M_ReadHeader(&reader, &clear.header);
        M_ReadU16s(&reader, clear.no_continues, SCORE_DIFFICULTY_COUNT);
        M_ReadU16s(&reader, clear.with_continues, SCORE_DIFFICULTY_COUNT);
        clear.can_skip_ending = Reader_ReadU8(&reader);
        clear.shot = Reader_ReadU8(&reader);
        Reader_ReadBytes(&reader, clear.reserved, sizeof(clear.reserved));
        if (clear.shot >= SCORE_SHOT_SLOT_COUNT) {
            break;
        }
        clears[clear.shot] = clear;
    }
}

void Saves_LoadPractice(
    const SCORE_FILE *const file, PRACTICE_SCORES practice[SCORE_SHOT_COUNT])
{
    const int32_t counts = SCORE_STAGE_COUNT * SCORE_DIFFICULTY_COUNT;
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        PRACTICE_SCORES *const scores = &practice[shot];
        memset(scores, 0, sizeof(*scores));
        scores->header = M_Header(
            &scores->header, M_PRACTICE_MAGIC, M_PRACTICE_SIZE,
            M_PRACTICE_VERSION);
        scores->shot = (uint8_t)shot;
    }
    bool past = false;
    for (M_CHUNKS chunks = M_FirstChunk(file); !past && M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (!M_Record(
                &chunks, M_PRACTICE_MAGIC, M_PRACTICE_VERSION, M_PRACTICE_SIZE,
                &reader, &past)) {
            continue;
        }
        PRACTICE_SCORES scores = {};
        M_ReadHeader(&reader, &scores.header);
        M_ReadU32s(&reader, &scores.play_count[0][0], counts);
        M_ReadU32s(&reader, &scores.scores[0][0], counts);
        scores.shot = Reader_ReadU8(&reader);
        scores.practised = Reader_ReadU8(&reader);
        Reader_ReadBytes(&reader, scores.reserved, sizeof(scores.reserved));
        if (scores.shot >= SCORE_SHOT_COUNT) {
            break;
        }
        practice[scores.shot] = scores;
    }
}

static bool M_CopyLastName(const SCORE_FILE *const file, LAST_NAME *const name)
{
    bool past = false;
    for (M_CHUNKS chunks = M_FirstChunk(file); !past && M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (M_Record(
                &chunks, M_LAST_NAME_MAGIC, M_VERSION, M_LAST_NAME_SIZE,
                &reader, &past)) {
            M_ReadHeader(&reader, &name->header);
            Reader_ReadBytes(&reader, name->name, sizeof(name->name));
            return true;
        }
    }
    return false;
}

bool Saves_LoadLastSpells(
    const SCORE_FILE *const file, LAST_SPELLS *const last_spells)
{
    bool past = false;
    for (M_CHUNKS chunks = M_FirstChunk(file); !past && M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (M_Record(
                &chunks, M_LAST_SPELLS_MAGIC, M_VERSION, M_LAST_SPELLS_SIZE,
                &reader, &past)) {
            M_ReadHeader(&reader, &last_spells->header);
            Reader_ReadBytes(
                &reader, last_spells->open, sizeof(last_spells->open));
            return true;
        }
    }
    return false;
}

void Saves_LoadPlayStats(const SCORE_FILE *const file, PLAY_STATS *const stats)
{
    bool past = false;
    for (M_CHUNKS chunks = M_FirstChunk(file); !past && M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (!M_Record(
                &chunks, M_PLAY_STATS_MAGIC, M_PLAY_STATS_VERSION,
                M_PLAY_STATS_SIZE, &reader, &past)) {
            continue;
        }
        M_ReadHeader(&reader, &stats->header);
        uint32_t *const times[] = {
            &stats->run_hours,    &stats->run_minutes,
            &stats->run_seconds,  &stats->run_milliseconds,
            &stats->play_hours,   &stats->play_minutes,
            &stats->play_seconds, &stats->play_milliseconds,
        };
        for (size_t i = 0; i < ARRAY_SIZE(times); i++) {
            *times[i] = Reader_ReadU32(&reader);
        }
        for (int32_t i = 0; i < PLAY_STATS_DIFFICULTY_COUNT; i++) {
            PLAY_COUNTS *const counts = &stats->counts[i];
            for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
                counts->plays[shot] = Reader_ReadI32(&reader);
            }
            counts->retries = Reader_ReadI32(&reader);
            counts->clears = Reader_ReadI32(&reader);
            counts->continues = Reader_ReadI32(&reader);
            counts->practices = Reader_ReadI32(&reader);
        }
        Reader_ReadBytes(&reader, stats->bgm_heard, sizeof(stats->bgm_heard));
    }
}

static void M_WriteHighScore(
    WRITER *const writer, const HIGH_SCORE *const entry, const int32_t shot,
    const int32_t difficulty)
{
    Writer_WriteU32(writer, entry->magic);
    Writer_WriteU16(writer, M_HIGH_SCORE_SIZE);
    Writer_WriteU16(writer, M_HIGH_SCORE_SIZE);
    Writer_WriteU8(writer, M_HIGH_SCORE_VERSION);
    Writer_WriteU8(writer, 0);
    Writer_WriteBytes(writer, entry->reserved, sizeof(entry->reserved));
    Writer_WriteU32(writer, entry->score);
    Writer_WriteF32(writer, entry->slowdown);
    Writer_WriteU8(writer, (uint8_t)shot);
    Writer_WriteU8(writer, (uint8_t)difficulty);
    Writer_WriteU8(writer, entry->stage);
    Writer_WriteBytes(writer, entry->name, sizeof(entry->name));
    Writer_WriteBytes(writer, entry->date, sizeof(entry->date));
    Writer_WriteU8(writer, entry->continues_used);
    Writer_WriteU8(writer, entry->reserved_27);
    Writer_WriteBytes(writer, entry->config, sizeof(entry->config));
    Writer_WriteI32(writer, entry->play_frames);
    Writer_WriteI32(writer, entry->point_items);
    Writer_WriteBytes(writer, entry->reserved_6c, sizeof(entry->reserved_6c));
    Writer_WriteI32(writer, entry->misses);
    Writer_WriteI32(writer, entry->bombs);
    Writer_WriteI32(writer, entry->last_spells);
    Writer_WriteI32(writer, entry->pauses);
    Writer_WriteI32(writer, entry->time_orbs);
    Writer_WriteI32(writer, entry->human_rate);
    Writer_WriteBytes(writer, entry->spell_cards, sizeof(entry->spell_cards));
    Writer_WriteU8(writer, entry->is_default);
    Writer_WriteU8(writer, entry->reserved_167);
}

static void M_WriteSpellCard(
    WRITER *const writer, const SPELL_CARD_HISTORY *const card,
    const int32_t index)
{
    const CHUNK_HEADER header = M_Header(
        &card->header, SPELL_CARD_MAGIC, M_SPELL_CARD_SIZE,
        M_SPELL_CARD_VERSION);
    M_WriteHeader(writer, &header);
    Writer_WriteU16(writer, (uint16_t)index);
    Writer_WriteU8(writer, card->checksum);
    Writer_WriteU8(writer, card->difficulty);
    Writer_WriteBytes(writer, card->name, sizeof(card->name));
    Writer_WriteBytes(writer, card->comment, sizeof(card->comment));
    Writer_WriteBytes(writer, card->note, sizeof(card->note));
    Writer_WriteBytes(writer, card->note2, sizeof(card->note2));
    M_WriteU32s(writer, card->max_bonus, SCORE_SHOT_SLOT_COUNT);
    M_WriteU32s(writer, card->attempts, SCORE_SHOT_SLOT_COUNT);
    M_WriteU32s(writer, card->captures, SCORE_SHOT_SLOT_COUNT);
    M_WriteU32s(writer, card->practice_max_bonus, SCORE_SHOT_SLOT_COUNT);
    M_WriteU32s(writer, card->practice_attempts, SCORE_SHOT_SLOT_COUNT);
    M_WriteU32s(writer, card->practice_captures, SCORE_SHOT_SLOT_COUNT);
    Writer_WriteBytes(writer, card->reserved, sizeof(card->reserved));
}

static void M_WriteClear(WRITER *const writer, const CLEARS *const clear)
{
    const CHUNK_HEADER header =
        M_Header(&clear->header, M_CLEAR_MAGIC, M_CLEAR_SIZE, M_CLEAR_VERSION);
    M_WriteHeader(writer, &header);
    for (int32_t i = 0; i < SCORE_DIFFICULTY_COUNT; i++) {
        Writer_WriteU16(writer, clear->no_continues[i]);
    }
    for (int32_t i = 0; i < SCORE_DIFFICULTY_COUNT; i++) {
        Writer_WriteU16(writer, clear->with_continues[i]);
    }
    Writer_WriteU8(writer, clear->can_skip_ending);
    Writer_WriteU8(writer, clear->shot);
    Writer_WriteBytes(writer, clear->reserved, sizeof(clear->reserved));
}

static void M_WritePractice(
    WRITER *const writer, const PRACTICE_SCORES *const scores)
{
    const int32_t counts = SCORE_STAGE_COUNT * SCORE_DIFFICULTY_COUNT;
    M_WriteHeader(writer, &scores->header);
    M_WriteU32s(writer, &scores->play_count[0][0], counts);
    M_WriteU32s(writer, &scores->scores[0][0], counts);
    Writer_WriteU8(writer, scores->shot);
    Writer_WriteU8(writer, scores->practised);
    Writer_WriteBytes(writer, scores->reserved, sizeof(scores->reserved));
}

static void M_WritePlayStats(
    WRITER *const writer, const PLAY_STATS *const stats)
{
    M_WriteHeader(writer, &stats->header);
    const uint32_t times[] = {
        stats->run_hours,        stats->run_minutes,       stats->run_seconds,
        stats->run_milliseconds, stats->play_hours,        stats->play_minutes,
        stats->play_seconds,     stats->play_milliseconds,
    };
    for (size_t i = 0; i < ARRAY_SIZE(times); i++) {
        Writer_WriteU32(writer, times[i]);
    }
    for (int32_t i = 0; i < PLAY_STATS_DIFFICULTY_COUNT; i++) {
        const PLAY_COUNTS *const counts = &stats->counts[i];
        for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
            Writer_WriteI32(writer, counts->plays[shot]);
        }
        Writer_WriteI32(writer, counts->retries);
        Writer_WriteI32(writer, counts->clears);
        Writer_WriteI32(writer, counts->continues);
        Writer_WriteI32(writer, counts->practices);
    }
    Writer_WriteBytes(writer, stats->bgm_heard, sizeof(stats->bgm_heard));
}

static void M_WriteChunks(
    WRITER *const writer,
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SAVES_PROGRESS *const progress)
{
    const CHUNK_HEADER th8k = M_Header(
        &(const CHUNK_HEADER) {}, M_TH8K_MAGIC, M_CHUNK_HEADER_SIZE, M_VERSION);
    M_WriteHeader(writer, &th8k);
    for (int32_t difficulty = 0; difficulty < SCORE_DIFFICULTY_COUNT;
         difficulty++) {
        for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
            const HIGH_SCORE_LIST *const list = &lists[difficulty][shot];
            for (int32_t i = 0; i < list->count; i++) {
                if (list->entries[i].magic == HIGH_SCORE_MAGIC) {
                    M_WriteHighScore(
                        writer, &list->entries[i], shot, difficulty);
                }
            }
        }
    }
    for (int32_t i = 0; i < SCORE_SHOT_SLOT_COUNT; i++) {
        M_WriteClear(writer, &progress->clears[i]);
    }
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        if (progress->spell_cards[i].header.magic == SPELL_CARD_MAGIC) {
            M_WriteSpellCard(writer, &progress->spell_cards[i], i);
        }
    }
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        if (progress->practice[shot].practised != 0) {
            M_WritePractice(writer, &progress->practice[shot]);
        }
    }
    M_WriteHeader(writer, &progress->last_name->header);
    Writer_WriteBytes(
        writer, progress->last_name->name, sizeof(progress->last_name->name));
    const LAST_SPELLS *const last_spells = progress->last_spells;
    const CHUNK_HEADER last_spells_header = M_Header(
        &last_spells->header, M_LAST_SPELLS_MAGIC, M_LAST_SPELLS_SIZE,
        M_VERSION);
    M_WriteHeader(writer, &last_spells_header);
    Writer_WriteBytes(writer, last_spells->open, sizeof(last_spells->open));
    M_WritePlayStats(writer, progress->play_stats);
    const CHUNK_HEADER version = M_Header(
        &(const CHUNK_HEADER) {}, M_GAME_VERSION_MAGIC, M_GAME_VERSION_SIZE,
        M_VERSION);
    M_WriteHeader(writer, &version);
    Writer_WriteBytes(writer, "0100d\0\0", 8);
    Writer_WriteU32(writer, M_EXE_SIZE);
    Writer_WriteU32(writer, M_EXE_CHECKSUM);
}

static void M_PutI32(uint8_t *const data, const int32_t at, const int32_t value)
{
    for (int32_t i = 0; i < 4; i++) {
        data[at + i] = (uint8_t)((uint32_t)value >> (8 * i));
    }
}

void Saves_WriteScoreFile(
    WRITER *const writer, const SCORE_FILE *const previous,
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SAVES_PROGRESS *const progress, const uint8_t key,
    const uint8_t random)
{
    WRITER plain;
    Writer_OpenBuffer(&plain, &g_HeapAllocator, nullptr);
    M_WriteChunks(&plain, lists, progress);
    size_t data_size;
    uint8_t *const chunks = Writer_TakeBuffer(&plain, &data_size);
    Result_Ignore(Writer_Close(&plain));
    WRITER packed;
    Writer_OpenBuffer(&packed, &g_HeapAllocator, nullptr);
    Lzss_Encode(chunks, data_size, &packed);
    Allocator_Free(&g_HeapAllocator, chunks, data_size);
    size_t packed_size;
    uint8_t *const body = Writer_TakeBuffer(&packed, &packed_size);
    Result_Ignore(Writer_Close(&packed));

    const int32_t size = M_HEADER_SIZE + (int32_t)packed_size;
    uint8_t *const data = Allocator_Alloc(&g_HeapAllocator, (size_t)size);
    memset(data, 0, M_HEADER_SIZE);
    // The original copies the header of the file it loaded, and with it
    // the in-memory pointer to its score list at 0xc; the port keeps the
    // loaded file's bytes there instead.
    if (previous->data != nullptr) {
        data[0] = previous->data[0];
        data[7] = previous->data[7];
        memcpy(data + 0xc, previous->data + 0xc, 4);
    }
    data[1] = key;
    data[4] = M_FILE_VERSION;
    data[6] = random;
    M_PutI32(data, 0x8, M_HEADER_SIZE);
    M_PutI32(data, 0x10, M_HEADER_SIZE + (int32_t)data_size);
    M_PutI32(data, 0x14, (int32_t)data_size);
    M_PutI32(data, 0x18, (int32_t)packed_size);
    memcpy(data + M_HEADER_SIZE, body, packed_size);
    Allocator_Free(&g_HeapAllocator, body, packed_size);
    const uint16_t checksum = M_Checksum(data, size);
    data[2] = (uint8_t)checksum;
    data[3] = (uint8_t)(checksum >> 8);
    uint8_t rolling = data[1];
    for (int32_t i = 2; i < size; i++) {
        const uint8_t plain_byte = data[i];
        rolling = M_RotateKey(rolling);
        data[i] ^= rolling;
        rolling = (uint8_t)(rolling + plain_byte);
    }
    uint8_t *const sealed = Allocator_Alloc(&g_HeapAllocator, (size_t)size);
    Crypt_Encrypt(data, (size_t)size, &m_ScoreKey, sealed);
    Allocator_Free(&g_HeapAllocator, data, (size_t)size);
    Writer_WriteBytes(writer, sealed, (size_t)size);
    Allocator_Free(&g_HeapAllocator, sealed, (size_t)size);
}

void Saves_LoadHighScoreLists(
    const SCORE_FILE *const file,
    HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT])
{
    for (int32_t difficulty = 0; difficulty < SCORE_DIFFICULTY_COUNT;
         difficulty++) {
        for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
            HIGH_SCORE_LIST *const list = &lists[difficulty][shot];
            Saves_ResetHighScores(list, difficulty);
            Saves_LoadHighScores(file, list, shot, difficulty);
        }
    }
}

bool Saves_LoadLastName(const SCORE_FILE *const file, LAST_NAME *const name)
{
    memset(name, 0, sizeof(*name));
    name->header =
        M_Header(&name->header, M_LAST_NAME_MAGIC, M_LAST_NAME_SIZE, M_VERSION);
    memcpy(name->name, "        ", 9);
    return M_CopyLastName(file, name);
}

void Saves_PutHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SAVES_PROGRESS *const progress)
{
    const uint8_t key = (uint8_t)Random_U16InRange(256);
    const uint8_t random = (uint8_t)Random_U16InRange(256);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(
        &writer, Saves_GetScoreFile(), lists, progress, key, random);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Saves_PutScoreFile(data, size);
}

static void M_FreePending(M_PENDING *const pending)
{
    Mem_Free(pending->path);
    if (pending->data != nullptr) {
        Allocator_Free(&g_HeapAllocator, pending->data, pending->size);
    }
    memset(pending, 0, sizeof(*pending));
}

// Queues the write of data to path, in Host_GetUserFiles, in place of a
// write to the same path still queued. Takes path and data.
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
    target->path = path;
    target->data = data;
    target->size = size;
}

// Reads the replay of size bytes of data into out, and keeps the bytes for
// playback when the replay is valid.
static void M_ReadReplay(
    const uint8_t *const data, const size_t size, const char *const path,
    const char *const label, SAVED_REPLAY *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    REPLAY_FILE *file = nullptr;
    if (!Result_Ignore(Replay_Load(&reader, &file))) {
        return;
    }
    if (strlen(path) < sizeof(out->path)) {
        out->valid = true;
        memcpy(out->path, path, strlen(path) + 1);
        snprintf(out->label, sizeof(out->label), "%s", label);
        Replay_Summarize(file, &out->summary);
        ReplayFiles_Add(path, Mem_Dup(data, size), size);
    }
    Replay_Free(file);
}

static void M_ReadFile(
    const char *const name, const char *const label, SAVED_REPLAY *const out)
{
    memset(out, 0, sizeof(*out));
    VFS *const files = Host_GetUserFiles();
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

// Returns whether name matches th8_ud????.rpy, ignoring the case of ASCII
// letters as Windows does.
static bool M_IsUserReplay(const char *const name)
{
    const char *const pattern = "th8_ud????.rpy";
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
    Vfs_List(Host_GetUserFiles(), M_REPLAY_DIR, M_ReadUserReplay, &found);
}

static void M_Forget(SAVED_REPLAY *const replays, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        if (replays[i].valid) {
            ReplayFiles_Remove(replays[i].path);
        }
        memset(&replays[i], 0, sizeof(replays[i]));
    }
}

static char *M_SlotName(const int32_t slot)
{
    return Str_Format(M_REPLAY_DIR "/th8_%.2d.rpy", slot + 1);
}

static void M_SlotLabel(const int32_t slot, char label[8])
{
    snprintf(label, 8, "No.%.2d", slot + 1);
}

static void M_ScanReplays(void)
{
    M_Forget(m_Saves.slots, SAVED_REPLAY_SLOT_COUNT);
    M_Forget(m_Saves.user, SAVED_REPLAY_USER_COUNT);
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        char *const name = M_SlotName(i);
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
    Result_Log(Saves_LoadScoreFile(reader, &m_Saves.score), LOG_LEVEL_INFO);
}

void Saves_Load(void)
{
    Saves_Free();
    VFS *const files = Host_GetUserFiles();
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
        Host_GetUserFiles(), pending->path, pending->data, pending->size);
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
    M_Forget(m_Saves.slots, SAVED_REPLAY_SLOT_COUNT);
    M_Forget(m_Saves.user, SAVED_REPLAY_USER_COUNT);
    m_Saves.scan_requested = false;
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

static SAVED_REPLAY *M_FindReplay(const char *const path)
{
    SAVED_REPLAY *const lists[] = { m_Saves.slots, m_Saves.user };
    const int32_t counts[] = {
        SAVED_REPLAY_SLOT_COUNT,
        SAVED_REPLAY_USER_COUNT,
    };
    for (int32_t list = 0; list < 2; list++) {
        for (int32_t i = 0; i < counts[list]; i++) {
            SAVED_REPLAY *const saved = &lists[list][i];
            if (saved->valid && strcmp(saved->path, path) == 0) {
                return saved;
            }
        }
    }
    return nullptr;
}

// Returns whether path names a file of the replay directory.
static bool M_IsInReplayDir(const char *const path)
{
    return strncmp(path, M_REPLAY_DIR "/", strlen(M_REPLAY_DIR) + 1) == 0;
}

// Returns the number of the replay slot at path, or -1.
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
    SAVED_REPLAY *const saved = M_FindReplay(path);
    const int32_t slot = saved == nullptr ? M_FindSlot(path) : -1;
    if (saved != nullptr) {
        char label[sizeof(saved->label)];
        memcpy(label, saved->label, sizeof(label));
        ReplayFiles_Remove(saved->path);
        M_ReadReplay(data, size, path, label, saved);
    } else if (slot >= 0) {
        char label[8];
        M_SlotLabel(slot, label);
        M_ReadReplay(data, size, path, label, &m_Saves.slots[slot]);
    } else {
        ReplayFiles_Add(path, Mem_Dup(data, size), size);
    }
    if (M_IsInReplayDir(path)) {
        M_Queue(Str_Dup(path), data, size);
    } else {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
}

char *Saves_GetSlotPath(const int32_t slot)
{
    return M_SlotName(slot);
}

const SAVED_REPLAY *Saves_GetSlot(const int32_t slot)
{
    return &m_Saves.slots[slot];
}

const SAVES_CLOCK *Saves_GetClock(void)
{
    return &m_Saves.clock;
}

void Saves_SetDate(const char *const date)
{
    snprintf(m_Saves.clock.date, sizeof(m_Saves.clock.date), "%s", date);
}

void Saves_CountFrames(const float tick_rate)
{
    if (!g_Session->run.playing) {
        return;
    }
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

bool Saves_RefusesReplays(void)
{
    return m_RefusesReplays;
}

void Saves_RefuseReplays(const bool refuse)
{
    m_RefusesReplays = refuse;
}
