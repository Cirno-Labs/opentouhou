#include "th095/saves.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_SCORE_PATH "scoreth095.dat"
#define M_REPLAY_DIR "replay"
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
#define M_BEST_SHOT_MAGIC 0x53545342 // "BSTS"
#define M_BEST_SHOT_HEADER_SIZE 0x18
#define M_PENDING_COUNT 3

typedef struct {
    char *path; // in Host_GetUserFiles
    uint8_t *data;
    size_t size;
} M_PENDING;

typedef struct {
    uint8_t *data;
    size_t size;
} M_FILE;

typedef struct {
    uint8_t *data;
    size_t size;
    M_PENDING pending[M_PENDING_COUNT];
    SCORE_FILE score;
    M_FILE best_shots[SCORE_SCENE_SLOT_COUNT];
    SAVED_REPLAY replays[SAVED_REPLAY_COUNT];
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

static void M_ReadRecordShot(READER *const reader, SCORE_BEST_SHOT *const out)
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
    M_ReadRecordShot(reader, &record->best_shot);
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

static void M_WriteRecordShot(WRITER *const writer, const SCORE_BEST_SHOT *in)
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
    M_WriteRecordShot(writer, &record->best_shot);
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

static char *M_GetBestShotPath(const int32_t level, const int32_t scene)
{
    if (level == SCORE_LEVEL_EXTRA) {
        return Str_Format("bestshot/bs_ex_%d.dat", scene + 1);
    }
    return Str_Format("bestshot/bs_%.2d_%d.dat", level + 1, scene + 1);
}

static size_t M_CountPixelBytes(const BEST_SHOT *const shot)
{
    return (size_t)shot->width * shot->height * shot->bytes_per_pixel;
}

static void M_PackBestShotHeader(
    const BEST_SHOT *const shot, uint8_t header[M_BEST_SHOT_HEADER_SIZE])
{
    const uint32_t magic = M_BEST_SHOT_MAGIC;
    memcpy(header, &magic, sizeof(magic));
    header[4] = shot->format;
    header[5] = shot->bytes_per_pixel;
    memcpy(header + 0x06, &shot->level, sizeof(shot->level));
    memcpy(header + 0x08, &shot->scene, sizeof(shot->scene));
    memcpy(header + 0x0a, &shot->version, sizeof(shot->version));
    memcpy(header + 0x0c, &shot->width, sizeof(shot->width));
    memcpy(header + 0x0e, &shot->height, sizeof(shot->height));
    memcpy(header + 0x10, &shot->score, sizeof(shot->score));
    memcpy(header + 0x14, &shot->slowdown, sizeof(shot->slowdown));
}

int32_t Saves_ChecksumBestShot(const BEST_SHOT *const shot)
{
    uint8_t header[M_BEST_SHOT_HEADER_SIZE];
    M_PackBestShotHeader(shot, header);
    const uint32_t sum = (uint32_t)M_SumWords(header, sizeof(header))
        + (uint32_t)M_SumWords(shot->comment, sizeof(shot->comment))
        + (uint32_t)M_SumWords(shot->pixels, M_CountPixelBytes(shot));
    return (int32_t)sum;
}

static RESULT M_ReadBestShot(
    const uint8_t *const data, const size_t size, BEST_SHOT *const shot)
{
    memset(shot, 0, sizeof(*shot));
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const uint32_t magic = Reader_ReadU32(&reader);
    shot->format = Reader_ReadU8(&reader);
    shot->bytes_per_pixel = Reader_ReadU8(&reader);
    shot->level = Reader_ReadU16(&reader);
    shot->scene = Reader_ReadU16(&reader);
    shot->version = Reader_ReadU16(&reader);
    shot->width = Reader_ReadU16(&reader);
    shot->height = Reader_ReadU16(&reader);
    shot->score = Reader_ReadI32(&reader);
    shot->slowdown = Reader_ReadF32(&reader);
    if (shot->format != BEST_SHOT_FORMAT_PIXELS) {
        Reader_ReadBytes(&reader, shot->comment, sizeof(shot->comment));
    }
    RESULT result = Reader_Result(&reader);
    const size_t pixel_size = M_CountPixelBytes(shot);
    if (IS_OK(result) && magic != M_BEST_SHOT_MAGIC) {
        result = FAIL("best shot has no BSTS magic");
    }
    if (IS_OK(result)
        && (pixel_size == 0
            || pixel_size / LZSS_MAX_UNPACKED_PER_PACKED
                > Reader_Remaining(&reader))) {
        result = FAIL("best shot sizes reach past its data");
    }
    if (IS_OK(result)) {
        shot->pixels = Mem_AllocZ(pixel_size);
        size_t decoded = 0;
        result =
            Lzss_Decode(&reader, shot->pixels, pixel_size, &decoded, nullptr);
    }
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        Saves_FreeBestShot(shot);
    }
    return result;
}

static void M_WriteBestShot(WRITER *const writer, const BEST_SHOT *const shot)
{
    uint8_t header[M_BEST_SHOT_HEADER_SIZE];
    M_PackBestShotHeader(shot, header);
    Writer_WriteBytes(writer, header, sizeof(header));
    Writer_WriteBytes(writer, shot->comment, sizeof(shot->comment));
    Lzss_Encode(shot->pixels, M_CountPixelBytes(shot), writer);
}

static void M_FreeFile(M_FILE *const file)
{
    if (file->data != nullptr) {
        Allocator_Free(&g_HeapAllocator, file->data, file->size);
    }
    file->data = nullptr;
    file->size = 0;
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

// Fills out from the replay at path, and keeps a copy of its data in
// ReplayFiles, when it loads.
static void M_ReadReplay(
    const char *const path, const uint8_t *const data, const size_t size,
    SAVED_REPLAY *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    REPLAY_FILE *file = nullptr;
    const bool loaded = Result_Ignore(Replay_Load(&reader, &file));
    Reader_Close(&reader);
    if (!loaded) {
        return;
    }
    if (strlen(path) < sizeof(out->path)) {
        out->valid = true;
        memcpy(out->path, path, strlen(path) + 1);
        Replay_Summarize(file, &out->summary);
        ReplayFiles_Add(path, Mem_Dup(data, size), size);
    }
    Replay_Free(file);
}

// Fills out from the replay at path, or leaves it not valid.
static void M_ReadReplayFile(const char *const path, SAVED_REPLAY *const out)
{
    memset(out, 0, sizeof(*out));
    ReplayFiles_Remove(path);
    uint8_t *data = nullptr;
    size_t size = 0;
    if (M_ReadUserFile(path, &data, &size)) {
        M_ReadReplay(path, data, size, out);
        Allocator_Free(&g_HeapAllocator, data, size);
    }
}

static bool M_IsUserReplay(const char *const name)
{
    const char *const pattern = "th95_ud????.rpy";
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
    M_ReadReplayFile(path, &m_Saves.replays[SAVED_REPLAY_SLOT_COUNT + *found]);
    Mem_Free(path);
    (*found)++;
}

static void M_ScanReplays(void)
{
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        char *const path = Saves_GetSlotPath(i);
        M_ReadReplayFile(path, &m_Saves.replays[i]);
        Mem_Free(path);
    }
    int32_t found = 0;
    Vfs_List(Host_GetUserFiles(), M_REPLAY_DIR, M_ReadUserReplay, &found);
}

void Saves_Load(void)
{
    Saves_Free();
    Saves_ResetScoreFile(&m_Saves.score);
    if (!M_ReadUserFile(M_SCORE_PATH, &m_Saves.data, &m_Saves.size)) {
        m_Saves.data = nullptr;
        m_Saves.size = 0;
    }
    for (int32_t level = 0; level < SCORE_LEVEL_COUNT; level++) {
        for (int32_t scene = 0; scene < m_SceneCounts[level]; scene++) {
            M_FILE *const file =
                &m_Saves.best_shots[level * SCORE_SCENE_STRIDE + scene];
            char *const path = M_GetBestShotPath(level, scene);
            if (!M_ReadUserFile(path, &file->data, &file->size)) {
                file->data = nullptr;
                file->size = 0;
            }
            Mem_Free(path);
        }
    }
    M_ScanReplays();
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
    for (int32_t i = 0; i < SCORE_SCENE_SLOT_COUNT; i++) {
        M_FreeFile(&m_Saves.best_shots[i]);
    }
    for (int32_t i = 0; i < SAVED_REPLAY_COUNT; i++) {
        if (m_Saves.replays[i].valid) {
            ReplayFiles_Remove(m_Saves.replays[i].path);
        }
    }
    memset(&m_Saves, 0, sizeof(m_Saves));
}

const SAVED_REPLAY *Saves_GetSlot(const int32_t slot)
{
    return &m_Saves.replays[slot];
}

char *Saves_GetSlotPath(const int32_t slot)
{
    return Str_Format(M_REPLAY_DIR "/th95_%.2d.rpy", slot + 1);
}

void Saves_PutReplayFile(
    const char *const path, uint8_t *const data, const size_t size)
{
    ReplayFiles_Remove(path);
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        char *const slot_path = Saves_GetSlotPath(i);
        if (strcmp(slot_path, path) == 0) {
            M_ReadReplay(path, data, size, &m_Saves.replays[i]);
        }
        Mem_Free(slot_path);
    }
    M_Queue(Str_Dup(path), data, size);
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

RESULT Saves_GetBestShot(
    const int32_t level, const int32_t scene, BEST_SHOT *const shot)
{
    const M_FILE *const file =
        &m_Saves.best_shots[level * SCORE_SCENE_STRIDE + scene];
    if (file->data == nullptr) {
        memset(shot, 0, sizeof(*shot));
        return FAIL("scene has no best shot");
    }
    return M_ReadBestShot(file->data, file->size, shot);
}

void Saves_PutBestShot(const BEST_SHOT *const shot)
{
    const int32_t level = shot->level - 1;
    const int32_t scene = shot->scene - 1;
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    M_WriteBestShot(&writer, shot);
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    M_FILE *const file =
        &m_Saves.best_shots[level * SCORE_SCENE_STRIDE + scene];
    M_FreeFile(file);
    file->data = data;
    file->size = size;
    M_Queue(M_GetBestShotPath(level, scene), Mem_Dup(data, size), size);
}

void Saves_FreeBestShot(BEST_SHOT *const shot)
{
    Mem_Free(shot->pixels);
    shot->pixels = nullptr;
}
