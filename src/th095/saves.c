#include "th095/saves.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/random.h"

#include <string.h>

#define M_SCORE_PATH "scoreth095.dat"
#define M_FILE_MAGIC 0x35394854 // "TH95"
#define M_FILE_VERSION 2
#define M_FILE_HEADER_SIZE 0x18
#define M_NEW_FILE_FLAGS 0x102
#define M_RECORD_TAG 0x4353 // "SC"
#define M_RECORD_VERSION 1
#define M_SETTINGS_TAG 0x5453 // "ST"
#define M_SETTINGS_VERSION 0
#define M_RECORD_HEADER_SIZE 0xc
#define M_RECORD_SIZE 0x60
#define M_SETTINGS_SIZE 0x458
#define M_SIZE_OFFSET 4
#define M_CHECKSUM_OFFSET 8
#define M_PENDING_COUNT 1

typedef struct {
    char *path; // in Host_GetUserFiles
    uint8_t *data;
    size_t size;
} M_PENDING;

typedef struct {
    uint8_t *data;
    size_t size;
    M_PENDING pending[M_PENDING_COUNT];
    SCORE_FILE score;
} M_SAVES;

static const CRYPT_KEY m_Key = { 0xac, 0x35, 0x10, 0 };

static const char m_BlankName[SCORE_REPLAY_NAME_BYTES] = "        ";

static const int8_t m_SceneCounts[SCORE_LEVEL_COUNT] = {
    6, 6, 8, 9, 8, 8, 8, 8, 8, 8, 8, 8,
};

static M_SAVES m_Saves;

// Adds up the 32-bit words of size bytes of data, a last partial word
// left out.
static int32_t M_SumWords(const uint8_t *const data, const size_t size)
{
    uint32_t sum = 0;
    for (size_t i = 0; i + sizeof(uint32_t) <= size; i += sizeof(uint32_t)) {
        uint32_t word = 0;
        memcpy(&word, data + i, sizeof(word));
        sum += word;
    }
    return (int32_t)sum;
}

// Returns the checksum of a record: the sum of its words with the
// checksum's own word as 0.
static int32_t M_Checksum(const uint8_t *const record, const uint32_t size)
{
    int32_t stored = 0;
    memcpy(&stored, record + M_CHECKSUM_OFFSET, sizeof(stored));
    return (int32_t)((uint32_t)M_SumWords(record, size) - (uint32_t)stored);
}

static void M_ReadPhotoScore(READER *const reader, PHOTO_SCORE *const out)
{
    out->score = Reader_ReadI32(reader);
    out->base_score = Reader_ReadI32(reader);
    out->bullet_count = Reader_ReadI32(reader);
    out->nearby_count = Reader_ReadI32(reader);
    out->nearby_bonus = Reader_ReadI32(reader);
    out->distance_rate = Reader_ReadF32(reader);
    out->boss_rate = Reader_ReadF32(reader);
    out->flags = Reader_ReadU32(reader);
}

static void M_ReadRecord(READER *const reader, SCORE_RECORD *const record)
{
    record->saved = true;
    record->high_score = Reader_ReadI32(reader);
    Reader_ReadBytes(reader, record->reserved_14, sizeof(record->reserved_14));
    M_ReadPhotoScore(reader, &record->best_shot);
    Reader_ReadBytes(reader, record->reserved_38, sizeof(record->reserved_38));
    record->best_shot_time = Reader_ReadI32(reader);
    record->best_shot_checksum = Reader_ReadI32(reader);
    record->attempts = Reader_ReadU32(reader);
    record->high_score_slowdown = Reader_ReadF32(reader);
    record->best_shot_slowdown = Reader_ReadF32(reader);
    record->flags = Reader_ReadU32(reader);
    Reader_ReadBytes(reader, record->reserved_54, sizeof(record->reserved_54));
}

static void M_ReadSettings(READER *const reader, SCORE_SETTINGS *const out)
{
    Reader_ReadBytes(reader, out->replay_name, sizeof(out->replay_name));
    out->reserved_15 = Reader_ReadU8(reader);
    out->last_level = Reader_ReadI16(reader);
    out->last_scene = Reader_ReadI16(reader);
    Reader_ReadBytes(reader, out->label_cursors, sizeof(out->label_cursors));
    for (int32_t i = 0; i < SCORE_RANDOM_COUNT; i++) {
        out->random[i] = Reader_ReadU16(reader);
    }
    Reader_ReadBytes(reader, out->reserved_422, sizeof(out->reserved_422));
}

static bool M_ReadSection(
    const uint8_t *const data, const uint32_t size, SCORE_FILE *const file)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const uint16_t tag = Reader_ReadU16(&reader);
    const uint16_t version = Reader_ReadU16(&reader);
    Reader_Skip(&reader, sizeof(uint32_t));
    const int32_t checksum = Reader_ReadI32(&reader);
    const bool valid = checksum == M_Checksum(data, size);
    bool known = true;
    if (tag == M_RECORD_TAG) {
        const int32_t scene = Reader_ReadI32(&reader);
        if (valid && version == M_RECORD_VERSION && size == M_RECORD_SIZE
            && scene >= 0 && scene < SCORE_SCENE_SLOT_COUNT) {
            M_ReadRecord(&reader, &file->records[scene]);
        }
    } else if (tag == M_SETTINGS_TAG) {
        if (valid && version == M_SETTINGS_VERSION && size == M_SETTINGS_SIZE) {
            M_ReadSettings(&reader, &file->settings);
        }
    } else {
        known = false;
    }
    Reader_Close(&reader);
    return known;
}

static RESULT M_ReadSections(
    const uint8_t *data, size_t remaining, SCORE_FILE *const file)
{
    while (remaining > 0) {
        FAIL_IF(remaining < M_RECORD_HEADER_SIZE, "score record is cut off");
        uint32_t size = 0;
        memcpy(&size, data + M_SIZE_OFFSET, sizeof(size));
        FAIL_IF(size < M_RECORD_HEADER_SIZE, "score record is too short");
        FAIL_IF(size > remaining, "score record reaches past the data");
        FAIL_IF(!M_ReadSection(data, size, file), "unknown score record");
        data += size;
        remaining -= size;
    }
    return OK;
}

static RESULT M_ReadPacked(READER *const reader, SCORE_FILE *const file)
{
    const uint32_t magic = Reader_ReadU32(reader);
    Reader_Skip(reader, sizeof(uint32_t));
    const uint16_t version = Reader_ReadU16(reader);
    Reader_Skip(reader, sizeof(uint16_t));
    const uint32_t flags = Reader_ReadU32(reader);
    const uint32_t packed_size = Reader_ReadU32(reader);
    const uint32_t size = Reader_ReadU32(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(magic != M_FILE_MAGIC, "score file has no TH95 magic");
    FAIL_IF(version != M_FILE_VERSION, "unsupported score file version");
    FAIL_IF(
        packed_size > Reader_Remaining(reader)
            || size / LZSS_MAX_UNPACKED_PER_PACKED > packed_size,
        "score file sizes reach past its data");
    uint8_t *const sealed =
        Reader_ReadAlloc(reader, packed_size, &g_HeapAllocator);
    uint8_t *const packed = Allocator_Alloc(&g_HeapAllocator, packed_size);
    CRYPT_KEY key = m_Key;
    key.limit = (int32_t)packed_size;
    Crypt_Decrypt(sealed, packed_size, &key, packed);
    Allocator_Free(&g_HeapAllocator, sealed, packed_size);
    uint8_t *const data = Allocator_AllocZ(&g_HeapAllocator, size);
    READER input;
    Reader_OpenBuffer(&input, packed, packed_size, nullptr);
    size_t decoded = 0;
    RESULT result = Lzss_Decode(&input, data, size, &decoded, nullptr);
    Reader_Close(&input);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    if (IS_OK(result)) {
        result = M_ReadSections(data, size, file);
    }
    Allocator_Free(&g_HeapAllocator, data, size);
    if (IS_OK(result)) {
        file->flags = flags;
    }
    return result;
}

RESULT Saves_ReadScoreFile(READER *const reader, SCORE_FILE *const file)
{
    file->flags = M_NEW_FILE_FLAGS;
    return M_ReadPacked(reader, file);
}

static void M_WritePhotoScore(WRITER *const writer, const PHOTO_SCORE *in)
{
    Writer_WriteI32(writer, in->score);
    Writer_WriteI32(writer, in->base_score);
    Writer_WriteI32(writer, in->bullet_count);
    Writer_WriteI32(writer, in->nearby_count);
    Writer_WriteI32(writer, in->nearby_bonus);
    Writer_WriteF32(writer, in->distance_rate);
    Writer_WriteF32(writer, in->boss_rate);
    Writer_WriteU32(writer, in->flags);
}

static void M_WriteRecord(WRITER *const writer, const SCORE_RECORD *record)
{
    Writer_WriteI32(writer, record->high_score);
    Writer_WriteBytes(writer, record->reserved_14, sizeof(record->reserved_14));
    M_WritePhotoScore(writer, &record->best_shot);
    Writer_WriteBytes(writer, record->reserved_38, sizeof(record->reserved_38));
    Writer_WriteI32(writer, record->best_shot_time);
    Writer_WriteI32(writer, record->best_shot_checksum);
    Writer_WriteU32(writer, record->attempts);
    Writer_WriteF32(writer, record->high_score_slowdown);
    Writer_WriteF32(writer, record->best_shot_slowdown);
    Writer_WriteU32(writer, record->flags);
    Writer_WriteBytes(writer, record->reserved_54, sizeof(record->reserved_54));
}

static void M_WriteSettings(WRITER *const writer, const SCORE_SETTINGS *in)
{
    Writer_WriteBytes(writer, in->replay_name, sizeof(in->replay_name));
    Writer_WriteU8(writer, in->reserved_15);
    Writer_WriteI16(writer, in->last_level);
    Writer_WriteI16(writer, in->last_scene);
    Writer_WriteBytes(writer, in->label_cursors, sizeof(in->label_cursors));
    for (int32_t i = 0; i < SCORE_RANDOM_COUNT; i++) {
        Writer_WriteU16(writer, in->random[i]);
    }
    Writer_WriteBytes(writer, in->reserved_422, sizeof(in->reserved_422));
}

// Writes the header of a record whose size and checksum M_SealRecord
// fills in.
static void M_WriteRecordHeader(
    WRITER *const writer, const uint16_t tag, const uint16_t version)
{
    Writer_WriteU16(writer, tag);
    Writer_WriteU16(writer, version);
    Writer_WriteU32(writer, 0);
    Writer_WriteU32(writer, 0);
}

static void M_SealRecord(uint8_t *const record, const uint32_t size)
{
    memcpy(record + M_SIZE_OFFSET, &size, sizeof(size));
    const int32_t checksum = M_Checksum(record, size);
    memcpy(record + M_CHECKSUM_OFFSET, &checksum, sizeof(checksum));
}

void Saves_WriteScoreFile(WRITER *const writer, const SCORE_FILE *const file)
{
    WRITER records;
    Writer_OpenBuffer(&records, &g_HeapAllocator, nullptr);
    size_t starts[SCORE_SCENE_SLOT_COUNT + 1];
    int32_t count = 0;
    for (int32_t i = 0; i < SCORE_SCENE_SLOT_COUNT; i++) {
        if (!file->records[i].saved) {
            continue;
        }
        starts[count++] = Writer_Tell(&records);
        M_WriteRecordHeader(&records, M_RECORD_TAG, M_RECORD_VERSION);
        Writer_WriteI32(&records, i);
        M_WriteRecord(&records, &file->records[i]);
    }
    starts[count++] = Writer_Tell(&records);
    M_WriteRecordHeader(&records, M_SETTINGS_TAG, M_SETTINGS_VERSION);
    M_WriteSettings(&records, &file->settings);
    const size_t end = Writer_Tell(&records);
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&records, &size);
    Result_Ignore(Writer_Close(&records));
    for (int32_t i = 0; i < count; i++) {
        const size_t next = i + 1 < count ? starts[i + 1] : end;
        M_SealRecord(data + starts[i], (uint32_t)(next - starts[i]));
    }
    WRITER packer;
    Writer_OpenBuffer(&packer, &g_HeapAllocator, nullptr);
    Lzss_Encode(data, end, &packer);
    size_t packed_size = 0;
    uint8_t *const packed = Writer_TakeBuffer(&packer, &packed_size);
    Result_Ignore(Writer_Close(&packer));
    Allocator_Free(&g_HeapAllocator, data, size);
    uint8_t *const sealed = Allocator_Alloc(&g_HeapAllocator, packed_size);
    CRYPT_KEY key = m_Key;
    key.limit = (int32_t)packed_size;
    Crypt_Encrypt(packed, packed_size, &key, sealed);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    Writer_WriteU32(writer, M_FILE_MAGIC);
    Writer_WriteU32(writer, (uint32_t)(packed_size + M_FILE_HEADER_SIZE));
    Writer_WriteU16(writer, M_FILE_VERSION);
    Writer_WriteU16(writer, 0);
    Writer_WriteU32(writer, file->flags);
    Writer_WriteU32(writer, (uint32_t)packed_size);
    Writer_WriteU32(writer, (uint32_t)end);
    Writer_WriteBytes(writer, sealed, packed_size);
    Allocator_Free(&g_HeapAllocator, sealed, packed_size);
}

void Saves_ResetScoreFile(SCORE_FILE *const file)
{
    memset(file, 0, sizeof(*file));
    file->flags = M_NEW_FILE_FLAGS;
    SCORE_SETTINGS *const settings = &file->settings;
    memcpy(settings->replay_name, m_BlankName, sizeof(settings->replay_name));
}

int32_t Saves_CountScenes(const int32_t level)
{
    return m_SceneCounts[level];
}

static void M_FreeScoreFile(void)
{
    if (m_Saves.data != nullptr) {
        Allocator_Free(&g_HeapAllocator, m_Saves.data, m_Saves.size);
    }
    m_Saves.data = nullptr;
    m_Saves.size = 0;
}

static void M_FreePending(M_PENDING *const pending)
{
    Mem_Free(pending->path);
    if (pending->data != nullptr) {
        Allocator_Free(&g_HeapAllocator, pending->data, pending->size);
    }
    memset(pending, 0, sizeof(*pending));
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
    target->path = path;
    target->data = data;
    target->size = size;
}

// Reads the file at path in Host_GetUserFiles into *data, a block from
// g_HeapAllocator, and returns whether it did. A missing file is no
// failure to log.
static bool M_ReadUserFile(
    const char *const path, uint8_t **const data, size_t *const size)
{
    VFS *const files = Host_GetUserFiles();
    READER reader;
    if (!Vfs_Exists(files, path)
        || !Result_Log(
            Vfs_Open(files, path, VFS_IN_MEMORY, &reader), LOG_LEVEL_WARNING)) {
        return false;
    }
    *size = Reader_Remaining(&reader);
    *data = Reader_ReadAlloc(&reader, *size, &g_HeapAllocator);
    const bool read = Result_Log(Reader_Result(&reader), LOG_LEVEL_WARNING);
    if (!read && *data != nullptr) {
        Allocator_Free(&g_HeapAllocator, *data, *size);
    }
    Reader_Close(&reader);
    return read;
}

void Saves_Load(void)
{
    Saves_Free();
    Saves_ResetScoreFile(&m_Saves.score);
    if (!M_ReadUserFile(M_SCORE_PATH, &m_Saves.data, &m_Saves.size)) {
        m_Saves.data = nullptr;
        m_Saves.size = 0;
    }
}

RESULT Saves_Write(void)
{
    RESULT first = OK;
    for (int32_t i = 0; i < M_PENDING_COUNT; i++) {
        M_PENDING *const pending = &m_Saves.pending[i];
        if (pending->path == nullptr) {
            continue;
        }
        const RESULT result = Vfs_Write(
            Host_GetUserFiles(), pending->path, pending->data, pending->size);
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
    M_FreeScoreFile();
    for (int32_t i = 0; i < M_PENDING_COUNT; i++) {
        M_FreePending(&m_Saves.pending[i]);
    }
    memset(&m_Saves, 0, sizeof(m_Saves));
}

void Saves_LoadScoreRecords(
    SCORE_RECORD records[SCORE_SCENE_SLOT_COUNT],
    SCORE_SETTINGS *const settings)
{
    SCORE_FILE *const file = &m_Saves.score;
    Saves_ResetScoreFile(file);
    for (int32_t i = 0; i < SCORE_RANDOM_COUNT; i++) {
        file->settings.random[i] = Random_U16();
    }
    if (m_Saves.data != nullptr) {
        READER reader;
        Reader_OpenBuffer(&reader, m_Saves.data, m_Saves.size, nullptr);
        Result_Log(Saves_ReadScoreFile(&reader, file), LOG_LEVEL_INFO);
        Reader_Close(&reader);
    }
    memcpy(records, file->records, sizeof(file->records));
    *settings = file->settings;
}

void Saves_PutScoreRecords(
    const SCORE_RECORD records[SCORE_SCENE_SLOT_COUNT],
    const SCORE_SETTINGS *const settings)
{
    SCORE_FILE *const file = &m_Saves.score;
    memcpy(file->records, records, sizeof(file->records));
    file->settings = *settings;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(&writer, file);
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    M_FreeScoreFile();
    m_Saves.data = data;
    m_Saves.size = size;
    M_Queue(Str_Dup(M_SCORE_PATH), Mem_Dup(data, size), size);
}
