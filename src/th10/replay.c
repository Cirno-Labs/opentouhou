#include "th10/replay.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <stdio.h>
#include <string.h>

#define M_MAGIC 0x72303174 // "t10r"
#define M_VERSION 5
#define M_HEADER_SIZE 0x24
#define M_SUMMARY_SIZE 0x64
#define M_NAME_BYTES 0xc
#define M_STAGE_INDEX_LIMIT 8
#define M_STAGE_INDEX_CAP 6
#define M_LAST_MAIN_STAGE 6

// Hold the offsets of the summary's fields.
#define M_SUMMARY_DATE 0xc
#define M_SUMMARY_SCORE 0x10
#define M_SUMMARY_SLOWDOWN 0x48
#define M_SUMMARY_STAGE_COUNT 0x4c
#define M_SUMMARY_CHARACTER 0x50
#define M_SUMMARY_SHOT_TYPE 0x54
#define M_SUMMARY_DIFFICULTY 0x58
#define M_SUMMARY_LAST_STAGE 0x5c
#define M_SUMMARY_CONTINUES 0x60

// Hold the offsets of a stage record's fields.
#define M_STAGE_RNG_SEED 0x2
#define M_STAGE_INPUT_COUNT 0x4
#define M_STAGE_DATA_SIZE 0x8
#define M_STAGE_SCORE 0xc
#define M_STAGE_CONTINUES 0x1b4

// The body's two cipher passes, undone in this order.
static const CRYPT_KEY m_Keys[] = {
    { 0xaa, 0xe1, 0x400, 0 },
    { 0x3d, 0x7a, 0x80, 0 },
};

static int32_t M_I32At(const uint8_t *const data, const size_t at)
{
    int32_t value = 0;
    memcpy(&value, data + at, sizeof(value));
    return value;
}

static void M_ReadName(const uint8_t *const body, REPLAY_FILE *const file)
{
    const uint8_t *const end = memchr(body, 0, M_NAME_BYTES);
    const size_t length = end != nullptr ? (size_t)(end - body) : M_NAME_BYTES;
    char *name = nullptr;
    if (Result_Ignore(Cp932_DecodeText((const char *)body, length, &name))) {
        snprintf(file->name, sizeof(file->name), "%s", name);
        Mem_Free(name);
    }
}

static void M_ReadSummary(REPLAY_FILE *const file)
{
    const uint8_t *const body = file->body;
    M_ReadName(body, file);
    file->date = (uint32_t)M_I32At(body, M_SUMMARY_DATE);
    file->score = M_I32At(body, M_SUMMARY_SCORE);
    memcpy(&file->slowdown, body + M_SUMMARY_SLOWDOWN, sizeof(float));
    file->character = M_I32At(body, M_SUMMARY_CHARACTER);
    file->shot_type = M_I32At(body, M_SUMMARY_SHOT_TYPE);
    file->difficulty = M_I32At(body, M_SUMMARY_DIFFICULTY);
    file->last_stage = M_I32At(body, M_SUMMARY_LAST_STAGE);
    file->continues = M_I32At(body, M_SUMMARY_CONTINUES);
}

static RESULT M_ReadStages(REPLAY_FILE *const file)
{
    const uint8_t *const body = file->body;
    const int32_t stage_count = M_I32At(body, M_SUMMARY_STAGE_COUNT);
    const int32_t count =
        stage_count >= M_STAGE_INDEX_LIMIT ? M_STAGE_INDEX_CAP : stage_count;
    size_t at = M_SUMMARY_SIZE;
    for (int32_t i = 0; i < count; i++) {
        FAIL_IF(
            file->body_size - at < REPLAY_STAGE_RECORD_SIZE,
            "replay stage record reaches past the data");
        int16_t number = 0;
        memcpy(&number, body + at, sizeof(number));
        const int32_t input_count = M_I32At(body, at + M_STAGE_INPUT_COUNT);
        const int32_t data_size = M_I32At(body, at + M_STAGE_DATA_SIZE);
        const size_t data_at = at + REPLAY_STAGE_RECORD_SIZE;
        FAIL_IF(
            number < 0 || number >= REPLAY_STAGE_SLOTS,
            "replay stage %d is out of range", number);
        FAIL_IF(
            data_size < 0 || (size_t)data_size > file->body_size - data_at
                || input_count < 0
                || input_count > data_size / REPLAY_INPUT_SIZE,
            "replay stage %d reaches past the data", number);
        REPLAY_STAGE *const stage = &file->stages[number];
        uint16_t seed = 0;
        memcpy(&seed, body + at + M_STAGE_RNG_SEED, sizeof(seed));
        stage->rng_seed = seed;
        stage->score = M_I32At(body, at + M_STAGE_SCORE);
        stage->continues = M_I32At(body, at + M_STAGE_CONTINUES);
        stage->record = body + at;
        stage->inputs = body + data_at;
        stage->input_count = input_count;
        at = data_at + (size_t)data_size;
    }
    return OK;
}

static RESULT M_Unpack(
    READER *const reader, const uint32_t packed_size, REPLAY_FILE *const file)
{
    uint8_t *packed = Reader_ReadAlloc(reader, packed_size, &g_HeapAllocator);
    uint8_t *plain = Allocator_Alloc(&g_HeapAllocator, packed_size);
    for (size_t i = 0; i < ARRAY_SIZE(m_Keys); i++) {
        CRYPT_KEY key = m_Keys[i];
        key.limit = (int32_t)packed_size;
        Crypt_Decrypt(packed, packed_size, &key, plain);
        uint8_t *const swap = packed;
        packed = plain;
        plain = swap;
    }
    Allocator_Free(&g_HeapAllocator, plain, packed_size);
    READER input;
    Reader_OpenBuffer(&input, packed, packed_size, nullptr);
    size_t decoded = 0;
    const RESULT result =
        Lzss_Decode(&input, file->body, file->body_size, &decoded, nullptr);
    Reader_Close(&input);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    return result;
}

static RESULT M_Read(READER *const reader, REPLAY_FILE *const file)
{
    const uint32_t magic = Reader_ReadU32(reader);
    const uint16_t version = Reader_ReadU16(reader);
    Reader_ReadBytes(reader, file->header, sizeof(file->header));
    const uint32_t packed_size = Reader_ReadU32(reader);
    const uint32_t size = Reader_ReadU32(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(magic != M_MAGIC, "replay has no t10r magic");
    FAIL_IF(version != M_VERSION, "unsupported replay version %d", version);
    FAIL_IF(
        packed_size > Reader_Remaining(reader) || packed_size > INT32_MAX
            || size < M_SUMMARY_SIZE
            || size / LZSS_MAX_UNPACKED_PER_PACKED > packed_size,
        "replay sizes reach past its data");
    file->body_size = size;
    file->body = Allocator_AllocZ(&g_HeapAllocator, size);
    MUST(M_Unpack(reader, packed_size, file));
    M_ReadSummary(file);
    return M_ReadStages(file);
}

RESULT Replay_Load(READER *const reader, REPLAY_FILE **const out)
{
    *out = nullptr;
    REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
    const RESULT result = M_Read(reader, file);
    if (!IS_OK(result)) {
        Replay_Free(file);
        return result;
    }
    *out = file;
    return OK;
}

void Replay_Free(REPLAY_FILE *const file)
{
    if (file == nullptr) {
        return;
    }
    if (file->body != nullptr) {
        Allocator_Free(&g_HeapAllocator, file->body, file->body_size);
    }
    Mem_Free(file);
}

void Replay_Summarize(const REPLAY_FILE *const file, REPLAY_SUMMARY *const out)
{
    memset(out, 0, sizeof(*out));
    memcpy(out->name, file->name, sizeof(out->name));
    out->date = file->date;
    out->score = file->score;
    out->slowdown = file->slowdown;
    out->character = file->character;
    out->shot_type = file->shot_type;
    out->difficulty = file->difficulty;
    out->last_stage = file->last_stage;
    out->continues = file->continues;
    for (int32_t i = 0; i < REPLAY_STAGE_SLOTS; i++) {
        if (file->stages[i].record == nullptr) {
            continue;
        }
        out->stages[i] = true;
        const REPLAY_STAGE *const next =
            i < M_LAST_MAIN_STAGE ? &file->stages[i + 1] : nullptr;
        if (next != nullptr && next->record != nullptr) {
            out->stage_scores[i] = next->score;
            out->stage_continues[i] = next->continues;
        } else {
            out->stage_scores[i] = file->score;
            out->stage_continues[i] = file->continues;
        }
    }
}
