#include "th11/replay.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "stg/crypt.h"
#include "stg/lzss.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define M_MAGIC 0x72313174
#define M_VERSION 4
#define M_HEADER_SIZE 0x24
#define M_SUMMARY_SIZE 0x70
#define M_NAME_SIZE 8
#define M_STAGE_INDEX_LIMIT 8
#define M_STAGE_INDEX_CAP 6
#define M_LAST_MAIN_STAGE 6
#define M_EXTRA_STAGE 7
#define M_CLEARED_STAGE 8
#define M_USER_MAGIC 0x52455355
#define M_USER_HEADER_SIZE 12

static const CRYPT_KEY m_Keys[] = {
    { 0xaa, 0xe1, 0x800, 0 },
    { 0x3d, 0x7a, 0x40, 0 },
};

static const char *const m_Characters[] = {
    "ReimuA ", "ReimuB ", "ReimuC ", "MarisaA", "MarisaB", "MarisaC",
};

static const char *const m_Difficulties[] = {
    "Easy   ", "Normal ", "Hard   ", "Lunatic", "Extra  ",
};

static RESULT M_ReadSummary(REPLAY_FILE *const file)
{
    READER reader;
    Reader_OpenBuffer(&reader, file->body, file->body_size, nullptr);
    char bytes[M_NAME_SIZE];
    Reader_ReadBytes(&reader, bytes, sizeof(bytes));
    const char *const end = memchr(bytes, 0, sizeof(bytes));
    const size_t length =
        end != nullptr ? (size_t)(end - bytes) : sizeof(bytes);
    char *name = nullptr;
    const RESULT converted = Cp932_Decode(bytes, length, &name);
    if (!IS_OK(converted)) {
        Reader_Close(&reader);
        return converted;
    }
    snprintf(file->name, sizeof(file->name), "%s", name);
    Mem_Free(name);
    Reader_Seek(&reader, 0xc);
    file->date = Reader_ReadI64(&reader);
    file->score = Reader_ReadI32(&reader);
    Reader_Seek(&reader, 0x50);
    file->config_flags = Reader_ReadU32(&reader);
    file->slowdown = Reader_ReadF32(&reader);
    Reader_ReadI32(&reader);
    file->character = Reader_ReadI32(&reader);
    file->partner = Reader_ReadI32(&reader);
    file->difficulty = Reader_ReadI32(&reader);
    file->last_stage = Reader_ReadI32(&reader);
    file->score_digit = Reader_ReadI32(&reader);
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    return result;
}

static RESULT M_ReadStages(REPLAY_FILE *const file)
{
    memset(file->stages, 0, sizeof(file->stages));
    READER reader;
    Reader_OpenBuffer(&reader, file->body, file->body_size, nullptr);
    Reader_Seek(&reader, 0x58);
    const int32_t stage_count = Reader_ReadI32(&reader);
    Reader_Close(&reader);
    FAIL_IF(stage_count < 0, "replay stage count is negative");
    const int32_t count =
        stage_count >= M_STAGE_INDEX_LIMIT ? M_STAGE_INDEX_CAP : stage_count;
    size_t at = M_SUMMARY_SIZE;
    for (int32_t i = 0; i < count; i++) {
        FAIL_IF(
            at > file->body_size
                || file->body_size - at < REPLAY_STAGE_RECORD_SIZE,
            "replay stage record reaches past the data");
        Reader_OpenBuffer(
            &reader, file->body + at, REPLAY_STAGE_RECORD_SIZE, nullptr);
        const int16_t number = Reader_ReadI16(&reader);
        const uint16_t seed = Reader_ReadU16(&reader);
        const int32_t input_count = Reader_ReadI32(&reader);
        const int32_t data_size = Reader_ReadI32(&reader);
        const int32_t score = Reader_ReadI32(&reader);
        Reader_Seek(&reader, 0x28);
        const int32_t score_digit = Reader_ReadI32(&reader);
        Reader_Close(&reader);
        FAIL_IF(
            number < 0 || number >= REPLAY_STAGE_SLOTS,
            "replay stage %d is out of range", number);
        const size_t data_at = at + REPLAY_STAGE_RECORD_SIZE;
        FAIL_IF(
            data_size < 0 || (size_t)data_size > file->body_size - data_at
                || input_count < 0
                || (uint32_t)input_count
                    > (uint32_t)data_size / REPLAY_INPUT_SIZE,
            "replay stage %d stream reaches past the data", number);
        const size_t inputs_size = (size_t)input_count * REPLAY_INPUT_SIZE;
        file->stages[number] = (REPLAY_STAGE) {
            .rng_seed = seed,
            .score = score,
            .score_digit = score_digit,
            .record = file->body + at,
            .inputs = file->body + data_at,
            .data_size = (size_t)data_size,
            .input_count = input_count,
            .fps = file->body + data_at + inputs_size,
            .fps_count = data_size - (int32_t)inputs_size,
        };
        at = data_at + (size_t)data_size;
    }
    return OK;
}

static RESULT M_Unpack(
    READER *const reader, const uint32_t packed_size, REPLAY_FILE *const file)
{
    uint8_t *packed = Reader_ReadAlloc(reader, packed_size, &g_HeapAllocator);
    MUST(Reader_Result(reader));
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
    RESULT result =
        Lzss_Decode(&input, file->body, file->body_size, &decoded, nullptr);
    Reader_Close(&input);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    if (IS_OK(result) && decoded != file->body_size) {
        result = FAIL("replay payload ends before its declared size");
    }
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
    FAIL_IF(magic != M_MAGIC, "replay has no t11r magic");
    FAIL_IF(version != M_VERSION, "unsupported replay version %d", version);
    FAIL_IF(
        packed_size > Reader_Remaining(reader) || packed_size > INT32_MAX
            || size < M_SUMMARY_SIZE || size > INT32_MAX
            || size / LZSS_MAX_UNPACKED_PER_PACKED > packed_size,
        "replay sizes reach past its data");
    file->body_size = size;
    file->body = Allocator_AllocZ(&g_HeapAllocator, size);
    MUST(M_Unpack(reader, packed_size, file));
    MUST(M_ReadSummary(file));
    return M_ReadStages(file);
}

static void M_WriteText(WRITER *const writer, const char *const text)
{
    Writer_WriteBytes(writer, text, strlen(text));
}

static RESULT M_CopyBody(const REPLAY_FILE *const file, REPLAY_FILE *const copy)
{
    FAIL_IF(
        file->body == nullptr || file->body_size < M_SUMMARY_SIZE
            || file->body_size > INT32_MAX,
        "replay body has %zu bytes", file->body_size);
    const char *const end = memchr(file->name, 0, sizeof(file->name));
    FAIL_IF(end == nullptr, "replay name is not terminated");
    char *name = nullptr;
    MUST(Cp932_Encode(file->name, (size_t)(end - file->name), &name));
    const size_t name_size = strlen(name);
    if (name_size > M_NAME_SIZE) {
        Mem_Free(name);
        return FAIL("replay name exceeds eight CP932 bytes");
    }
    WRITER body;
    Writer_OpenBuffer(&body, &g_HeapAllocator, nullptr);
    Writer_WriteBytes(&body, file->body, file->body_size);
    Writer_Seek(&body, 0);
    Writer_WriteBytes(&body, name, name_size);
    for (size_t i = name_size; i < M_NAME_SIZE; i++) {
        Writer_WriteU8(&body, ' ');
    }
    Mem_Free(name);
    Writer_Seek(&body, 0xc);
    Writer_WriteI64(&body, file->date);
    Writer_WriteI32(&body, file->score);
    Writer_Seek(&body, 0x50);
    Writer_WriteU32(&body, file->config_flags);
    Writer_WriteF32(&body, file->slowdown);
    Writer_Seek(&body, 0x5c);
    Writer_WriteI32(&body, file->character);
    Writer_WriteI32(&body, file->partner);
    Writer_WriteI32(&body, file->difficulty);
    Writer_WriteI32(&body, file->last_stage);
    Writer_WriteI32(&body, file->score_digit);
    *copy = *file;
    copy->body = Writer_TakeBuffer(&body, &copy->body_size);
    Result_Ignore(Writer_Close(&body));
    MUST(M_ReadSummary(copy));
    return M_ReadStages(copy);
}

static RESULT M_PrintInfo(WRITER *const text, const REPLAY_FILE *const file)
{
    FAIL_IF(
        file->character < 0 || file->character >= 2 || file->partner < 0
            || file->partner >= 3,
        "replay character/partner is out of range");
    FAIL_IF(
        file->difficulty < 0
            || (size_t)file->difficulty >= ARRAY_SIZE(m_Difficulties),
        "replay difficulty is out of range");
    const time_t timestamp = (time_t)file->date;
    FAIL_IF((int64_t)timestamp != file->date, "replay date is out of range");
    const struct tm *const date = localtime(&timestamp);
    FAIL_IF(date == nullptr, "replay date is out of range");
    char *line = Str_Format(
        "東方地霊殿 リプレイファイル情報\r\nVersion 1.00a\r\n"
        "Name %s\r\nDate %.2d/%.2d/%.2d %.2d:%.2d\r\n"
        "Chara %s\r\nRank %s\r\n",
        file->name, date->tm_year % 100, date->tm_mon + 1, date->tm_mday,
        date->tm_hour, date->tm_min,
        m_Characters[file->character * 3 + file->partner],
        m_Difficulties[file->difficulty]);
    M_WriteText(text, line);
    Mem_Free(line);
    int32_t first = 0;
    int32_t last = 0;
    for (int32_t i = 0; i < REPLAY_STAGE_SLOTS; i++) {
        if (file->stages[i].record == nullptr) {
            continue;
        }
        if (first == 0) {
            first = i;
        }
        last = i;
    }
    if (file->last_stage >= M_CLEARED_STAGE) {
        M_WriteText(
            text,
            first == M_EXTRA_STAGE //
                ? "Extra Stage Clear\r\n"
                : "Stage All Clear\r\n");
    } else if (first == last && first == M_EXTRA_STAGE) {
        M_WriteText(text, "Extra Stage\r\n");
    } else {
        line = first == last //
            ? Str_Format("Stage %d\r\n", first)
            : Str_Format("Stage %d ～ %d\r\n", first, last);
        M_WriteText(text, line);
        Mem_Free(line);
    }
    line = Str_Format(
        "Score %d\r\nSlow Rate %2.2f\r\n", file->score, (double)file->slowdown);
    M_WriteText(text, line);
    Mem_Free(line);
    return OK;
}

static RESULT M_WriteUser(
    WRITER *const writer, const uint8_t kind, const char *const utf8,
    const size_t size)
{
    char *text = nullptr;
    MUST(Cp932_Encode(utf8, size, &text));
    const size_t length = strlen(text);
    const size_t used = M_USER_HEADER_SIZE + length + 1;
    const size_t padded = (used + 3) & ~(size_t)3;
    Writer_WriteU32(writer, M_USER_MAGIC);
    Writer_WriteU32(writer, (uint32_t)padded);
    Writer_WriteU8(writer, kind);
    Writer_WriteU8(writer, 0);
    Writer_WriteU16(writer, 0);
    Writer_WriteBytes(writer, text, length);
    for (size_t i = used - 1; i < padded; i++) {
        Writer_WriteU8(writer, 0);
    }
    Mem_Free(text);
    return Writer_Result(writer);
}

static RESULT M_WriteUsers(WRITER *const writer, const REPLAY_FILE *const file)
{
    WRITER text;
    Writer_OpenBuffer(&text, &g_HeapAllocator, nullptr);
    RESULT result = M_PrintInfo(&text, file);
    size_t size;
    const size_t length = Writer_Tell(&text);
    char *const info = (char *)Writer_TakeBuffer(&text, &size);
    Result_Ignore(Writer_Close(&text));
    if (IS_OK(result)) {
        result = M_WriteUser(writer, 0, info, length);
    }
    Allocator_Free(&g_HeapAllocator, info, size);
    MUST(result);
    const char *const comment = "コメントを書けます";
    return M_WriteUser(writer, 1, comment, strlen(comment));
}

static RESULT M_WritePacked(WRITER *const writer, const REPLAY_FILE *const file)
{
    WRITER packer;
    Writer_OpenBuffer(&packer, &g_HeapAllocator, nullptr);
    Lzss_Encode(file->body, file->body_size, &packer);
    size_t packed_size;
    uint8_t *const packed = Writer_TakeBuffer(&packer, &packed_size);
    Result_Ignore(Writer_Close(&packer));
    if (packed_size > INT32_MAX - M_HEADER_SIZE) {
        Allocator_Free(&g_HeapAllocator, packed, packed_size);
        return FAIL("packed replay exceeds the file size range");
    }
    uint8_t *const sealed = Allocator_Alloc(&g_HeapAllocator, packed_size);
    uint8_t *data = packed;
    uint8_t *out = sealed;
    for (size_t i = ARRAY_SIZE(m_Keys); i-- > 0;) {
        CRYPT_KEY key = m_Keys[i];
        key.limit = (int32_t)packed_size;
        Crypt_Encrypt(data, packed_size, &key, out);
        uint8_t *const swap = data;
        data = out;
        out = swap;
    }
    WRITER header;
    Writer_OpenBuffer(&header, &g_HeapAllocator, nullptr);
    Writer_WriteBytes(&header, file->header, sizeof(file->header));
    Writer_Seek(&header, 6);
    Writer_WriteU32(&header, (uint32_t)(packed_size + M_HEADER_SIZE));
    size_t header_size;
    uint8_t *const bytes = Writer_TakeBuffer(&header, &header_size);
    Result_Ignore(Writer_Close(&header));
    Writer_WriteU32(writer, M_MAGIC);
    Writer_WriteU16(writer, M_VERSION);
    Writer_WriteBytes(writer, bytes, header_size);
    Writer_WriteU32(writer, (uint32_t)packed_size);
    Writer_WriteU32(writer, (uint32_t)file->body_size);
    Writer_WriteBytes(writer, data, packed_size);
    Allocator_Free(&g_HeapAllocator, bytes, header_size);
    Allocator_Free(&g_HeapAllocator, packed, packed_size);
    Allocator_Free(&g_HeapAllocator, sealed, packed_size);
    MUST(Writer_Result(writer));
    return M_WriteUsers(writer, file);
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
    if (file != nullptr) {
        if (file->body != nullptr) {
            Allocator_Free(&g_HeapAllocator, file->body, file->body_size);
        }
        Mem_Free(file);
    }
}

void Replay_Summarize(const REPLAY_FILE *const file, REPLAY_SUMMARY *const out)
{
    memset(out, 0, sizeof(*out));
    memcpy(out->name, file->name, sizeof(out->name));
    out->date = file->date;
    out->score = file->score;
    out->score_digit = file->score_digit;
    out->slowdown = file->slowdown;
    out->character = file->character;
    out->partner = file->partner;
    out->difficulty = file->difficulty;
    out->last_stage = file->last_stage;
    for (int32_t i = 0; i < REPLAY_STAGE_SLOTS; i++) {
        if (file->stages[i].record == nullptr) {
            continue;
        }
        out->stages[i] = true;
        const REPLAY_STAGE *const next =
            i < M_LAST_MAIN_STAGE ? &file->stages[i + 1] : nullptr;
        out->stage_scores[i] = next != nullptr && next->record != nullptr
            ? next->score
            : file->score;
        out->stage_score_digits[i] = next != nullptr && next->record != nullptr
            ? next->score_digit
            : file->score_digit;
    }
}

RESULT Replay_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    REPLAY_FILE copy = {};
    RESULT result = M_CopyBody(file, &copy);
    if (IS_OK(result)) {
        result = M_WritePacked(writer, &copy);
    }
    if (copy.body != nullptr) {
        Allocator_Free(&g_HeapAllocator, copy.body, copy.body_size);
    }
    return result;
}
