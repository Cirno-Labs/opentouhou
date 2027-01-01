#include "th11/saves.h"

#include "th11/random.h"

#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/vfs.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_SCORE_PATH "scoreth11.dat"
#define M_FILE_MAGIC 0x31314854 // "TH11"
#define M_FILE_VERSION 4
#define M_FILE_HEADER_SIZE 0x18
#define M_NEW_FILE_FLAGS 0x100
#define M_RECORD_TAG 0x5243 // "CR"
#define M_SETTINGS_TAG 0x5453 // "ST"
#define M_RECORD_HEADER_SIZE 0xc
#define M_RECORD_SIZE 0x68d4
#define M_SETTINGS_SIZE 0x448
#define M_CHECKSUM_START 8
#define M_DEFAULT_TOP_SCORE 1000000
#define M_DEFAULT_SCORE_STEP 100000
#define M_PENDING_COUNT 2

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
    SAVED_REPLAY replays[SAVED_REPLAY_SLOT_COUNT];
    bool replay_scan_requested;
    bool replays_ready;
} M_SAVES;

static const CRYPT_KEY m_Key = { 0xac, 0x35, 0x10, 0 };

static const char m_DefaultName[HIGH_SCORE_NAME_BYTES] = "--------";
static const char m_BlankName[HIGH_SCORE_NAME_BYTES] = "        ";

static const int8_t m_SpellDifficulty[SPELL_CARD_COUNT] = {
    2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2,
    3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3,
    0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0,
    1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1,
    2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2,
    3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3,
    0, 1, 2, 3, 0, 1, 2, 3, 0, 1, 2, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
};

static M_SAVES m_Saves;

static void M_ReadHighScore(READER *const reader, HIGH_SCORE *const entry)
{
    entry->score = Reader_ReadI32(reader);
    entry->stage = Reader_ReadU8(reader);
    entry->continues = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, entry->name, sizeof(entry->name));
    entry->reserved = Reader_ReadU8(reader);
    entry->date = Reader_ReadI64(reader);
    entry->slowdown = Reader_ReadF32(reader);
}

static void M_ReadSpellCard(
    READER *const reader, SPELL_CARD_HISTORY *const card)
{
    Reader_ReadBytes(reader, card->name, sizeof(card->name));
    card->captures = Reader_ReadI32(reader);
    card->attempts = Reader_ReadI32(reader);
    card->index = Reader_ReadI32(reader);
    card->difficulty = Reader_ReadI32(reader);
}

static void M_ReadRecord(READER *const reader, SCORE_RECORD *const record)
{
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
            M_ReadHighScore(reader, &record->high_scores[d][i]);
        }
    }
    record->play_count = Reader_ReadI32(reader);
    record->play_frames = Reader_ReadI32(reader);
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        record->clears[d] = Reader_ReadI32(reader);
    }
    for (int32_t d = 0; d < SCORE_DIFFICULTY_EXTRA; d++) {
        for (int32_t s = 0; s < PRACTICE_STAGE_COUNT; s++) {
            PRACTICE_SCORE *const practice = &record->practice[d][s];
            practice->score = Reader_ReadI32(reader);
            practice->cleared = Reader_ReadU8(reader) != 0;
            practice->open = Reader_ReadU8(reader) != 0;
            Reader_ReadBytes(
                reader, practice->reserved_06, sizeof(practice->reserved_06));
        }
    }
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        M_ReadSpellCard(reader, &record->spell_cards[i]);
    }
}

static void M_ReadFlags(READER *const reader, bool *const flags, size_t count)
{
    for (size_t i = 0; i < count; i++) {
        flags[i] = Reader_ReadU8(reader) != 0;
    }
}

static void M_ReadSettings(READER *const reader, SCORE_SETTINGS *const out)
{
    Reader_ReadBytes(reader, out->last_name, sizeof(out->last_name));
    out->reserved_15 = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->bad_endings, sizeof(out->bad_endings));
    Reader_ReadBytes(reader, out->cleared, sizeof(out->cleared));
    out->any_cleared = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, out->reserved_23, sizeof(out->reserved_23));
    M_ReadFlags(reader, out->bgm_heard, SCORE_BGM_COUNT);
    for (int32_t i = 0; i < SCORE_RANDOM_COUNT; i++) {
        out->random[i] = Reader_ReadU16(reader);
    }
    Reader_ReadBytes(reader, out->reserved_446, sizeof(out->reserved_446));
}

static uint32_t M_Checksum(const uint8_t *const record, const uint32_t size)
{
    uint32_t sum = 0;
    for (uint32_t i = M_CHECKSUM_START; i < size; i++) {
        sum += record[i];
    }
    return sum;
}

static bool M_ReadSection(
    const uint8_t *const data, const uint32_t size, SCORE_FILE *const file)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const uint16_t tag = Reader_ReadU16(&reader);
    const uint16_t version = Reader_ReadU16(&reader);
    const uint32_t checksum = Reader_ReadU32(&reader);
    Reader_Skip(&reader, sizeof(uint32_t));
    const bool valid = version == 0 && checksum == M_Checksum(data, size);
    bool known = true;
    if (tag == M_RECORD_TAG) {
        const int32_t shot = Reader_ReadI32(&reader);
        if (valid && size == M_RECORD_SIZE && shot >= 0
            && shot < SCORE_SHOT_SLOT_COUNT) {
            M_ReadRecord(&reader, &file->records[shot]);
        }
    } else if (tag == M_SETTINGS_TAG) {
        if (valid && size == M_SETTINGS_SIZE) {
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
        READER header;
        Reader_OpenBuffer(
            &header, data + M_CHECKSUM_START, sizeof(uint32_t), nullptr);
        const uint32_t size = Reader_ReadU32(&header);
        Reader_Close(&header);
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
    FAIL_IF(magic != M_FILE_MAGIC, "score file has no TH11 magic");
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
    if (IS_OK(result)) {
        result = Reader_Result(&input);
    }
    Reader_Close(&input);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    if (IS_OK(result) && decoded != size) {
        result = FAIL("score payload is cut off");
    }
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

static void M_WriteHighScore(WRITER *const writer, const HIGH_SCORE *entry)
{
    Writer_WriteI32(writer, entry->score);
    Writer_WriteU8(writer, entry->stage);
    Writer_WriteU8(writer, entry->continues);
    Writer_WriteBytes(writer, entry->name, sizeof(entry->name));
    Writer_WriteU8(writer, entry->reserved);
    Writer_WriteI64(writer, entry->date);
    Writer_WriteF32(writer, entry->slowdown);
}

static void M_WriteRecord(WRITER *const writer, const SCORE_RECORD *record)
{
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
            M_WriteHighScore(writer, &record->high_scores[d][i]);
        }
    }
    Writer_WriteI32(writer, record->play_count);
    Writer_WriteI32(writer, record->play_frames);
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        Writer_WriteI32(writer, record->clears[d]);
    }
    for (int32_t d = 0; d < SCORE_DIFFICULTY_EXTRA; d++) {
        for (int32_t s = 0; s < PRACTICE_STAGE_COUNT; s++) {
            const PRACTICE_SCORE *const practice = &record->practice[d][s];
            Writer_WriteI32(writer, practice->score);
            Writer_WriteU8(writer, practice->cleared ? 1 : 0);
            Writer_WriteU8(writer, practice->open ? 1 : 0);
            Writer_WriteBytes(
                writer, practice->reserved_06, sizeof(practice->reserved_06));
        }
    }
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        const SPELL_CARD_HISTORY *const card = &record->spell_cards[i];
        Writer_WriteBytes(writer, card->name, sizeof(card->name));
        Writer_WriteI32(writer, card->captures);
        Writer_WriteI32(writer, card->attempts);
        Writer_WriteI32(writer, card->index);
        Writer_WriteI32(writer, card->difficulty);
    }
}

static void M_WriteFlags(
    WRITER *const writer, const bool *const flags, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        Writer_WriteU8(writer, flags[i] ? 1 : 0);
    }
}

static void M_WriteSettings(WRITER *const writer, const SCORE_SETTINGS *in)
{
    Writer_WriteBytes(writer, in->last_name, sizeof(in->last_name));
    Writer_WriteU8(writer, in->reserved_15);
    Writer_WriteBytes(writer, in->bad_endings, sizeof(in->bad_endings));
    Writer_WriteBytes(writer, in->cleared, sizeof(in->cleared));
    Writer_WriteU8(writer, in->any_cleared);
    Writer_WriteBytes(writer, in->reserved_23, sizeof(in->reserved_23));
    M_WriteFlags(writer, in->bgm_heard, SCORE_BGM_COUNT);
    for (int32_t i = 0; i < SCORE_RANDOM_COUNT; i++) {
        Writer_WriteU16(writer, in->random[i]);
    }
    Writer_WriteBytes(writer, in->reserved_446, sizeof(in->reserved_446));
}

void Saves_WriteScoreFile(WRITER *const writer, const SCORE_FILE *const file)
{
    WRITER records;
    Writer_OpenBuffer(&records, &g_HeapAllocator, nullptr);
    size_t starts[SCORE_SHOT_SLOT_COUNT + 1];
    for (int32_t i = 0; i < SCORE_SHOT_SLOT_COUNT; i++) {
        starts[i] = Writer_Tell(&records);
        Writer_WriteU16(&records, M_RECORD_TAG);
        Writer_WriteU16(&records, 0);
        Writer_WriteU32(&records, 0);
        Writer_WriteU32(&records, M_RECORD_SIZE);
        Writer_WriteI32(&records, i);
        M_WriteRecord(&records, &file->records[i]);
    }
    starts[SCORE_SHOT_SLOT_COUNT] = Writer_Tell(&records);
    Writer_WriteU16(&records, M_SETTINGS_TAG);
    Writer_WriteU16(&records, 0);
    Writer_WriteU32(&records, 0);
    Writer_WriteU32(&records, M_SETTINGS_SIZE);
    M_WriteSettings(&records, &file->settings);
    const size_t end = Writer_Tell(&records);
    size_t size = 0;
    uint8_t *const unsealed = Writer_TakeBuffer(&records, &size);
    Writer_WriteBytes(&records, unsealed, size);
    for (int32_t i = 0; i <= SCORE_SHOT_SLOT_COUNT; i++) {
        const size_t next = i < SCORE_SHOT_SLOT_COUNT ? starts[i + 1] : end;
        const uint32_t checksum =
            M_Checksum(unsealed + starts[i], (uint32_t)(next - starts[i]));
        Writer_Seek(&records, starts[i] + sizeof(uint32_t));
        Writer_WriteU32(&records, checksum);
    }
    Allocator_Free(&g_HeapAllocator, unsealed, size);
    uint8_t *const data = Writer_TakeBuffer(&records, &size);
    Result_Ignore(Writer_Close(&records));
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

static void M_ResetRecord(SCORE_RECORD *const record)
{
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        for (int32_t i = 0; i < HIGH_SCORE_LIST_SIZE; i++) {
            HIGH_SCORE *const entry = &record->high_scores[d][i];
            entry->score = M_DEFAULT_TOP_SCORE - i * M_DEFAULT_SCORE_STEP;
            entry->stage = 1;
            memcpy(entry->name, m_DefaultName, sizeof(entry->name));
        }
    }
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        record->spell_cards[i].index = i;
        record->spell_cards[i].difficulty = m_SpellDifficulty[i];
    }
}

void Saves_ResetScoreFile(SCORE_FILE *const file)
{
    memset(file, 0, sizeof(*file));
    file->flags = M_NEW_FILE_FLAGS;
    for (int32_t i = 0; i < SCORE_SHOT_SLOT_COUNT; i++) {
        M_ResetRecord(&file->records[i]);
    }
    SCORE_SETTINGS *const settings = &file->settings;
    memcpy(settings->last_name, m_BlankName, sizeof(settings->last_name));
}

int32_t Saves_CountSpellCards(const int32_t difficulty)
{
    int32_t count = 0;
    for (int32_t i = 0; i < SPELL_CARD_COUNT; i++) {
        if (m_SpellDifficulty[i] == difficulty) {
            count++;
        }
    }
    return count;
}

int32_t Saves_GetSpellCardDifficulty(const int32_t card)
{
    return m_SpellDifficulty[card];
}

static void M_ClearReplays(void)
{
    for (int32_t i = 0; i < SAVED_REPLAY_SLOT_COUNT; i++) {
        SAVED_REPLAY *const entry = &m_Saves.replays[i];
        if (entry->path[0] != 0) {
            ReplayFiles_Remove(entry->path);
        }
        memset(entry, 0, sizeof(*entry));
    }
}

static RESULT M_ParseReplay(
    const char *const path, const uint8_t *const data, const size_t size,
    const REPLAY_CALENDAR *const calendar, SAVED_REPLAY *const out)
{
    FAIL_IF(strlen(path) >= sizeof(out->path), "Replay path is too long");
    READER reader;
    Reader_OpenBuffer(&reader, data, size, path);
    REPLAY_FILE *file = nullptr;
    const RESULT result = Replay_Load(&reader, &file);
    Reader_Close(&reader);
    MUST(result);
    memset(out, 0, sizeof(*out));
    Replay_Summarize(file, &out->summary);
    const REPLAY_SUMMARY *const summary = &out->summary;
    out->valid = summary->character >= 0 && summary->character < 2
        && summary->partner >= 0 && summary->partner < 3
        && summary->difficulty >= 0 && summary->difficulty < 5
        && summary->last_stage >= 0 && summary->last_stage < 10;
    if (out->valid) {
        strcpy(out->path, path);
        // Shows the name up to its first zero, within its 8 bytes and the
        // 4 after them: the original prints it with %s, which runs on
        // past the 8. The port stops after 12.
        const size_t limit = SAVED_REPLAY_NAME_BYTES - 1;
        const uint8_t *const end = memchr(file->body, 0, limit);
        const size_t length =
            end != nullptr ? (size_t)(end - file->body) : limit;
        memcpy(out->display_name, file->body, length);
        out->calendar = *calendar;
    }
    Replay_Free(file);
    FAIL_IF(!out->valid, "Replay menu metadata is out of range");
    return OK;
}

static void M_ReadReplay(const char *const path, SAVED_REPLAY *const out)
{
    READER reader;
    VFS *const files = Host_GetUserFiles();
    if (!Vfs_Exists(files, path)
        || !Result_Log(
            Vfs_Open(files, path, VFS_IN_MEMORY, &reader), LOG_LEVEL_WARNING)) {
        return;
    }
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    const bool read = Result_Log(Reader_Result(&reader), LOG_LEVEL_WARNING);
    Reader_Close(&reader);
    const REPLAY_CALENDAR blank = {};
    if (read
        && Result_Log(
            M_ParseReplay(path, data, size, &blank, out), LOG_LEVEL_WARNING)) {
        Replay_GetCalendar(out->summary.date, &out->calendar);
        ReplayFiles_Add(path, data, size);
    } else {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
}

static void M_ReadUserReplay(void *const user, const char *const name)
{
    int32_t *const slot = user;
    if (*slot >= SAVED_REPLAY_SLOT_COUNT || strlen(name) < 11) {
        return;
    }
    char *bytes = nullptr;
    if (!Result_Ignore(Cp932_Encode(name, strlen(name), &bytes))) {
        return;
    }
    if (strlen(bytes) < 11) {
        Mem_Free(bytes);
        return;
    }
    char prefix[8];
    memcpy(prefix, bytes, 7);
    prefix[7] = 0;
    const char *tag = bytes + 7;
    int32_t count = 0;
    while (*tag != 0 && *tag != '.' && count < 4) {
        tag += Cp932_IsLeadByte((uint8_t)*tag) && tag[1] != 0 ? 2 : 1;
        count++;
    }
    if (Str_EqualIgnoreCase(prefix, "th11_ud")
        && Str_EqualIgnoreCase(tag, ".rpy")) {
        char *const path = Str_Format("replay/%s", name);
        SAVED_REPLAY *const entry = &m_Saves.replays[(*slot)++];
        M_ReadReplay(path, entry);
        // Preserve the four-byte filename label, including a short tag's dot.
        const size_t remaining = strlen(bytes + 7);
        memcpy(entry->user_label, bytes + 7, remaining < 4 ? remaining : 4);
        Mem_Free(path);
    }
    Mem_Free(bytes);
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

static RESULT M_Queue(char *const path, uint8_t *const data, const size_t size)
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
        Mem_Free(path);
        Allocator_Free(&g_HeapAllocator, data, size);
        return FAIL("The save queue is full");
    }
    M_FreePending(target);
    target->path = path;
    target->data = data;
    target->size = size;
    return OK;
}

static void M_LoadScoreFile(void)
{
    Saves_ResetScoreFile(&m_Saves.score);
    VFS *const files = Host_GetUserFiles();
    READER reader;
    if (!Vfs_Exists(files, M_SCORE_PATH)
        || !Result_Log(
            Vfs_Open(files, M_SCORE_PATH, VFS_IN_MEMORY, &reader),
            LOG_LEVEL_WARNING)) {
        return;
    }
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    if (Result_Log(Reader_Result(&reader), LOG_LEVEL_WARNING)) {
        m_Saves.data = data;
        m_Saves.size = size;
    } else if (data != nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
    }
    Reader_Close(&reader);
}

void Saves_Load(void)
{
    Saves_Free();
    M_LoadScoreFile();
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
    M_ClearReplays();
    M_FreeScoreFile();
    for (int32_t i = 0; i < M_PENDING_COUNT; i++) {
        M_FreePending(&m_Saves.pending[i]);
    }
    memset(&m_Saves, 0, sizeof(m_Saves));
}

void Saves_LoadScoreRecords(
    SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT], SCORE_SETTINGS *const settings)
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
    const SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT],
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
    Result_Log(
        M_Queue(Str_Dup(M_SCORE_PATH), Mem_Dup(data, size), size),
        LOG_LEVEL_WARNING);
}

RESULT Saves_PutReplayFile(
    const int32_t slot, uint8_t *const data, const size_t size,
    const REPLAY_CALENDAR *const calendar)
{
    if (slot < 0 || slot >= SAVED_REPLAY_NUMBERED_COUNT || data == nullptr
        || calendar == nullptr) {
        Allocator_Free(&g_HeapAllocator, data, size);
        return FAIL("Invalid replay save arguments");
    }
    char *const path = Str_Format("replay/th11_%.2d.rpy", slot + 1);
    SAVED_REPLAY entry;
    const RESULT result = M_ParseReplay(path, data, size, calendar, &entry);
    if (!IS_OK(result)) {
        Mem_Free(path);
        Allocator_Free(&g_HeapAllocator, data, size);
        return result;
    }
    uint8_t *const cached = Mem_Dup(data, size);
    const RESULT queued = M_Queue(path, data, size);
    if (!IS_OK(queued)) {
        Allocator_Free(&g_HeapAllocator, cached, size);
        return queued;
    }
    m_Saves.replays[slot] = entry;
    ReplayFiles_Add(entry.path, cached, size);
    return OK;
}

void Saves_RequestReplayScan(void)
{
    M_ClearReplays();
    m_Saves.replay_scan_requested = true;
    m_Saves.replays_ready = false;
}

void Saves_ScanReplays(void)
{
    if (!m_Saves.replay_scan_requested) {
        return;
    }
    for (int32_t i = 0; i < SAVED_REPLAY_NUMBERED_COUNT; i++) {
        char *const path = Str_Format("replay/th11_%.2d.rpy", i + 1);
        M_ReadReplay(path, &m_Saves.replays[i]);
        Mem_Free(path);
    }
    int32_t slot = SAVED_REPLAY_NUMBERED_COUNT;
    Vfs_List(Host_GetUserFiles(), "replay", M_ReadUserReplay, &slot);
    m_Saves.replay_scan_requested = false;
    m_Saves.replays_ready = true;
}

bool Saves_AreReplaysReady(void)
{
    return m_Saves.replays_ready;
}

const SAVED_REPLAY *Saves_GetSlot(const int32_t slot)
{
    return slot >= 0 && slot < SAVED_REPLAY_SLOT_COUNT //
        ? &m_Saves.replays[slot]
        : nullptr;
}
