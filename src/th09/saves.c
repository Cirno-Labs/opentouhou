#include "th09/saves.h"

#include "th09/replay.h"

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

#define M_HEADER_SIZE 0x18
#define M_FILE_VERSION 4
#define M_VERSION 1
#define M_HIGH_SCORE_VERSION 2
#define M_PLAY_STATS_VERSION 3

#define M_MAX_DATA_SIZE 0xa0000
#define M_TH9K_MAGIC 0x4b394854
#define M_LAST_NAME_MAGIC 0x4d4e534c
#define M_PLAY_STATS_MAGIC 0x54534c50
#define M_GAME_VERSION_MAGIC 0x4d535256
#define M_CHUNK_HEADER_SIZE 12
#define M_HIGH_SCORE_SIZE 0x2c
#define M_LAST_NAME_SIZE 0x18
#define M_PLAY_STATS_SIZE 0x1fc
#define M_GAME_VERSION_SIZE 0x1c
// Identify retail th09.exe 1.50a, as the game version chunk names it.
#define M_EXE_SIZE ((uint32_t)685056)
#define M_EXE_CHECKSUM ((uint32_t)0xabee4c8f)
#define M_SCORE_PATH "score.dat"
#define M_REPLAY_DIR "replay"
#define M_USER_PATTERN "th9_ud????.rpy"
// Where the four characters of a th9_ud file's label start in its name.
#define M_USER_LABEL_START 6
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
    SAVED_REPLAY slots[SAVED_REPLAY_SLOT_COUNT];
    SAVED_REPLAY user[SAVED_REPLAY_USER_COUNT];
    // Counts the scans of the replay directory.
    int32_t scan;
    bool scan_requested;
} M_SAVES;

static const CRYPT_KEY m_ScoreKey = { 0x3a, 0xcd, 0x100, 0xc00 };

static M_SAVES m_Saves;
static char m_Date[9] = "00/01/01";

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
        chunks.left = M_I32At(file, 0xc) - M_HEADER_SIZE;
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
    out->size = Reader_ReadU16(reader);
    out->size2 = Reader_ReadU16(reader);
    out->version = Reader_ReadU8(reader);
    out->is_new = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->reserved, sizeof(out->reserved));
    out->score = Reader_ReadU32(reader);
    out->slowdown = Reader_ReadF32(reader);
    out->character = Reader_ReadU8(reader);
    out->difficulty = Reader_ReadU8(reader);
    out->rank = Reader_ReadU8(reader);
    out->reserved_17 = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->name, sizeof(out->name));
    Reader_ReadBytes(reader, out->date, sizeof(out->date));
    out->reserved_2a = Reader_ReadU8(reader);
    out->continues_used = Reader_ReadU8(reader);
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

// Returns whether every chunk lies in the data with a size, and a TH9K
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
        if (chunks.magic == M_TH9K_MAGIC) {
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
    Reader_Skip(&fields, 4);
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
        size_t decoded = 0;
        result = Lzss_Decode(
            &input, file.data + M_HEADER_SIZE, (size_t)data_size, &decoded,
            nullptr);
        Reader_Close(&input);
        if (IS_OK(result) && decoded != (size_t)data_size) {
            result = FAIL("score file data is truncated");
        }
        if (IS_OK(result) && !M_HasValidChunks(&file)) {
            result = FAIL("score file has an invalid chunk or no TH9K chunk");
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
    HIGH_SCORE_LIST *const list, const int32_t character,
    const int32_t difficulty)
{
    memset(list, 0, sizeof(*list));
    for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
        HIGH_SCORE *const entry = &list->entries[i];
        entry->magic = HIGH_SCORE_MAGIC;
        entry->size = M_HIGH_SCORE_SIZE;
        entry->size2 = M_HIGH_SCORE_SIZE;
        entry->version = M_HIGH_SCORE_VERSION;
        entry->score = (uint32_t)(SCORE_DEFAULT_HIGH_SCORE - i * 20000);
        entry->character = (uint8_t)character;
        entry->difficulty = (uint8_t)difficulty;
        entry->rank = (uint8_t)i;
        memcpy(entry->name, "No Name ", sizeof(entry->name));
        memcpy(entry->date, "--/--", 6);
    }
}

int32_t Saves_InsertHighScore(
    HIGH_SCORE_LIST *const list, const HIGH_SCORE *const entry)
{
    int32_t place = 0;
    while (place < HIGH_SCORE_LIST_SIZE
           && entry->score < list->entries[place].score) {
        place++;
    }
    if (place >= HIGH_SCORE_LIST_SIZE) {
        return place;
    }
    for (int32_t i = HIGH_SCORE_LIST_SIZE - 1; i > place; i--) {
        list->entries[i] = list->entries[i - 1];
        list->entries[i].rank = (uint8_t)i;
    }
    list->entries[place] = *entry;
    list->entries[place].rank = (uint8_t)place;
    return place;
}

void Saves_LoadHighScoreLists(
    const SCORE_FILE *const file,
    HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT])
{
    for (int32_t difficulty = 0; difficulty < SCORE_DIFFICULTY_COUNT;
         difficulty++) {
        for (int32_t character = 0; character < SCORE_CHARACTER_COUNT;
             character++) {
            Saves_ResetHighScores(
                &lists[difficulty][character], character, difficulty);
        }
    }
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
        if (entry.character >= SCORE_CHARACTER_COUNT
            || entry.difficulty >= SCORE_DIFFICULTY_COUNT
            || entry.rank >= HIGH_SCORE_LIST_SIZE) {
            return;
        }
        lists[entry.difficulty][entry.character].entries[entry.rank] = entry;
    }
}

bool Saves_LoadLastName(const SCORE_FILE *const file, LAST_NAME *const name)
{
    memset(name, 0, sizeof(*name));
    name->header.magic = M_LAST_NAME_MAGIC;
    name->header.size = M_LAST_NAME_SIZE;
    name->header.size2 = M_LAST_NAME_SIZE;
    name->header.version = M_VERSION;
    memcpy(name->name, "        ", 9);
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

static void M_ReadPlayStats(READER *const reader, PLAY_STATS *const stats)
{
    M_ReadHeader(reader, &stats->header);
    uint32_t *const times[] = {
        &stats->run_hours,    &stats->run_minutes,
        &stats->run_seconds,  &stats->run_milliseconds,
        &stats->play_hours,   &stats->play_minutes,
        &stats->play_seconds, &stats->play_milliseconds,
    };
    for (size_t i = 0; i < ARRAY_SIZE(times); i++) {
        *times[i] = Reader_ReadU32(reader);
    }
    Reader_ReadBytes(reader, stats->bgm_heard, sizeof(stats->bgm_heard));
    Reader_ReadBytes(reader, stats->versus_open, sizeof(stats->versus_open));
    Reader_ReadBytes(reader, stats->story_open, sizeof(stats->story_open));
    Reader_ReadBytes(reader, stats->extra_open, sizeof(stats->extra_open));
    const int32_t count = SCORE_CHARACTER_COUNT * PLAY_STATS_CLEAR_SLOT_COUNT;
    M_ReadU32s(reader, (uint32_t *)&stats->clears[0][0], count);
}

void Saves_LoadPlayStats(const SCORE_FILE *const file, PLAY_STATS *const stats)
{
    bool past = false;
    for (M_CHUNKS chunks = M_FirstChunk(file); !past && M_ReadChunk(&chunks);
         M_NextChunk(&chunks)) {
        READER reader;
        if (M_Record(
                &chunks, M_PLAY_STATS_MAGIC, M_PLAY_STATS_VERSION,
                M_PLAY_STATS_SIZE, &reader, &past)) {
            M_ReadPlayStats(&reader, stats);
        }
    }
}

static void M_WriteHighScore(
    WRITER *const writer, const HIGH_SCORE *const entry)
{
    Writer_WriteU32(writer, entry->magic);
    Writer_WriteU16(writer, entry->size);
    Writer_WriteU16(writer, entry->size2);
    Writer_WriteU8(writer, entry->version);
    Writer_WriteU8(writer, entry->is_new);
    Writer_WriteBytes(writer, entry->reserved, sizeof(entry->reserved));
    Writer_WriteU32(writer, entry->score);
    Writer_WriteF32(writer, entry->slowdown);
    Writer_WriteU8(writer, entry->character);
    Writer_WriteU8(writer, entry->difficulty);
    Writer_WriteU8(writer, entry->rank);
    Writer_WriteU8(writer, entry->reserved_17);
    Writer_WriteBytes(writer, entry->name, sizeof(entry->name));
    Writer_WriteBytes(writer, entry->date, sizeof(entry->date));
    Writer_WriteU8(writer, entry->reserved_2a);
    Writer_WriteU8(writer, entry->continues_used);
}

static void M_WriteHighScores(
    WRITER *const writer,
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT])
{
    for (int32_t character = 0; character < SCORE_CHARACTER_COUNT;
         character++) {
        for (int32_t difficulty = 0; difficulty < SCORE_DIFFICULTY_COUNT;
             difficulty++) {
            const HIGH_SCORE_LIST *const list = &lists[difficulty][character];
            for (int32_t rank = 0; rank < HIGH_SCORE_LIST_SIZE; rank++) {
                M_WriteHighScore(writer, &list->entries[rank]);
            }
        }
    }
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
    M_WriteU32s(writer, times, ARRAY_SIZE(times));
    Writer_WriteBytes(writer, stats->bgm_heard, sizeof(stats->bgm_heard));
    Writer_WriteBytes(writer, stats->versus_open, sizeof(stats->versus_open));
    Writer_WriteBytes(writer, stats->story_open, sizeof(stats->story_open));
    Writer_WriteBytes(writer, stats->extra_open, sizeof(stats->extra_open));
    const int32_t count = SCORE_CHARACTER_COUNT * PLAY_STATS_CLEAR_SLOT_COUNT;
    M_WriteU32s(writer, (const uint32_t *)&stats->clears[0][0], count);
}

static void M_WriteChunks(
    WRITER *const writer,
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT],
    const SAVES_PROGRESS *const progress,
    const SAVES_CHUNK order[SAVES_CHUNK_COUNT])
{
    const CHUNK_HEADER th9k = {
        .magic = M_TH9K_MAGIC,
        .size = M_CHUNK_HEADER_SIZE,
        .size2 = M_CHUNK_HEADER_SIZE,
        .version = M_VERSION,
    };
    M_WriteHeader(writer, &th9k);
    for (int32_t i = 0; i < SAVES_CHUNK_COUNT; i++) {
        switch (order[i]) {
        case SAVES_CHUNK_HIGH_SCORES:
            M_WriteHighScores(writer, lists);
            break;
        case SAVES_CHUNK_LAST_NAME:
            M_WriteHeader(writer, &progress->last_name->header);
            Writer_WriteBytes(
                writer, progress->last_name->name,
                sizeof(progress->last_name->name));
            break;
        case SAVES_CHUNK_PLAY_STATS:
            M_WritePlayStats(writer, progress->play_stats);
            break;
        case SAVES_CHUNK_COUNT:
            break;
        }
    }
    const CHUNK_HEADER version = {
        .magic = M_GAME_VERSION_MAGIC,
        .size = M_GAME_VERSION_SIZE,
        .size2 = M_GAME_VERSION_SIZE,
        .version = M_VERSION,
    };
    M_WriteHeader(writer, &version);
    Writer_WriteBytes(writer, "0150a\0\0", 8);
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
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT],
    const SAVES_PROGRESS *const progress,
    const SAVES_CHUNK order[SAVES_CHUNK_COUNT], const uint8_t key,
    const uint8_t random)
{
    WRITER plain;
    Writer_OpenBuffer(&plain, &g_HeapAllocator, nullptr);
    M_WriteChunks(&plain, lists, progress, order);
    size_t data_size = 0;
    uint8_t *const chunks = Writer_TakeBuffer(&plain, &data_size);
    Result_Ignore(Writer_Close(&plain));
    WRITER packed;
    Writer_OpenBuffer(&packed, &g_HeapAllocator, nullptr);
    Lzss_Encode(chunks, data_size, &packed);
    Allocator_Free(&g_HeapAllocator, chunks, data_size);
    size_t packed_size = 0;
    uint8_t *const body = Writer_TakeBuffer(&packed, &packed_size);
    Result_Ignore(Writer_Close(&packed));

    const int32_t size = M_HEADER_SIZE + (int32_t)packed_size;
    uint8_t *const data = Allocator_Alloc(&g_HeapAllocator, (size_t)size);
    memset(data, 0, M_HEADER_SIZE);
    if (previous->data != nullptr) {
        data[0] = previous->data[0];
        data[7] = previous->data[7];
    }
    data[1] = key;
    data[4] = M_FILE_VERSION;
    data[6] = random;
    M_PutI32(data, 0x8, M_HEADER_SIZE);
    M_PutI32(data, 0xc, M_HEADER_SIZE + (int32_t)data_size);
    M_PutI32(data, 0x10, (int32_t)data_size);
    M_PutI32(data, 0x14, (int32_t)packed_size);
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

void Saves_PutHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT],
    const SAVES_PROGRESS *const progress)
{
    SAVES_CHUNK order[SAVES_CHUNK_COUNT] = {};
    uint32_t left = (1u << SAVES_CHUNK_COUNT) - 1;
    int32_t placed = 0;
    while (left != 0) {
        const uint32_t chunk = Random_U32InRange(SAVES_CHUNK_COUNT);
        if ((left & 1u << chunk) != 0) {
            order[placed++] = (SAVES_CHUNK)chunk;
            left &= ~(1u << chunk);
        }
    }
    const uint8_t key = (uint8_t)Random_U16InRange(256);
    const uint8_t random = (uint8_t)Random_U16InRange(256);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(
        &writer, Saves_GetScoreFile(), lists, progress, order, key, random);
    size_t size = 0;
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

// Returns whether name matches th9_ud????.rpy, ignoring the case of ASCII
// letters as Windows does.
static bool M_IsUserReplay(const char *const name)
{
    const char *const pattern = M_USER_PATTERN;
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
    char label[8];
    snprintf(label, sizeof(label), "%.4s", name + M_USER_LABEL_START);
    M_ReadFile(path, label, &m_Saves.user[*found]);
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
    return Str_Format(M_REPLAY_DIR "/th9_%.2d.rpy", slot + 1);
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

const SAVED_REPLAY *Saves_GetUserReplay(const int32_t index)
{
    return &m_Saves.user[index];
}

void Saves_SetDate(const char *const date)
{
    snprintf(m_Date, sizeof(m_Date), "%s", date);
}

const char *Saves_GetDate(void)
{
    return m_Date;
}
