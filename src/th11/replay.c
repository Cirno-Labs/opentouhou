#include "th11/replay.h"

#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/frame_timing.h"
#include "th11/random.h"
#include "th11/saves.h"
#include "th11/session.h"
#include "th11/strings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/replay_files.h"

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

#define M_SEGMENT_EVENT_COUNT 900
#define M_FPS_INTERVAL 30
#define M_SKIP_INTERVAL 6
#define M_CALC_PRIORITY 11
#define M_PACING_PRIORITY 27
#define M_DRAW_PRIORITY 56
#define M_FPS_LOW 30
#define M_FPS_MEDIUM 50
#define M_FPS_LIMIT 256.0
#define M_FPS_MAX 255

typedef enum {
    M_STAGE_NUMBER = 0,
    M_STAGE_SEED = 2,
    M_STAGE_EVENTS = 4,
    M_STAGE_BYTES = 8,
    M_STAGE_SCORE = 0xc,
    M_STAGE_POWER = 0x10,
    M_STAGE_POINT = 0x14,
    M_STAGE_LIVES = 0x18,
    M_STAGE_FRAGMENTS = 0x1a,
    M_STAGE_RANK = 0x1c,
    M_STAGE_X = 0x20,
    M_STAGE_Y = 0x24,
    M_STAGE_CONTINUES = 0x28,
    M_STAGE_EXTENDS = 0x2c,
    M_STAGE_FOCUS = 0x30,
    M_STAGE_GRAZE = 0x34,
    M_STAGE_OPTION_MODE = 0x38,
    M_STAGE_KEYS = 0x3c,
    M_STAGE_NEW_RUN = 0x8c,
} M_STAGE_OFFSET;

typedef struct M_SEGMENT {
    struct M_SEGMENT *next;
    int32_t event_count;
    int32_t sample_count;
    uint8_t events[M_SEGMENT_EVENT_COUNT * REPLAY_INPUT_SIZE];
    uint8_t samples[M_SEGMENT_EVENT_COUNT];
} M_SEGMENT;

typedef struct {
    uint8_t *record;
    M_SEGMENT *first;
    M_SEGMENT *last;
    int32_t event_cursor;
    size_t sample_cursor;
} M_RUNTIME_STAGE;

static REPLAY m_Replay;
const REPLAY *const g_Replay = &m_Replay;
static struct {
    const REPLAY_GAME *game;
    REPLAY_FILE *file;
    uint8_t header[M_SUMMARY_SIZE];
    M_RUNTIME_STAGE stages[REPLAY_STAGE_SLOTS];
    CHAIN_ELEM calc;
    CHAIN_ELEM pacing;
    CHAIN_ELEM draw;
    bool discarding;
} m_Runtime;

static const CRYPT_KEY m_Keys[] = {
    { 0xaa, 0xe1, 0x800, 0 },
    { 0x3d, 0x7a, 0x40, 0 },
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
        Reader_Seek(&reader, M_STAGE_CONTINUES);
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

static RESULT M_PrintInfo(
    WRITER *const text, const REPLAY_FILE *const file,
    const REPLAY_CALENDAR *calendar)
{
    FAIL_IF(
        file->character < 0 || file->character >= 2 || file->partner < 0
            || file->partner >= 3,
        "replay character/partner is out of range");
    FAIL_IF(
        file->difficulty < 0 || file->difficulty >= SCORE_DIFFICULTY_COUNT,
        "replay difficulty is out of range");
    REPLAY_CALENDAR converted;
    if (calendar == nullptr) {
        Replay_GetCalendar(file->date, &converted);
        calendar = &converted;
    }
    FAIL_IF(!calendar->valid, "replay date is out of range");
    char *line = Str_Format(
        "東方地霊殿 リプレイファイル情報\r\nVersion 1.00a\r\n"
        "Name %s\r\nDate %.2d/%.2d/%.2d %.2d:%.2d\r\n"
        "Chara %s\r\nRank %s\r\n",
        file->name, calendar->year, calendar->month, calendar->day,
        calendar->hour, calendar->minute,
        g_Strings
            [STRING_SHOT_TYPE_REIMU_A + file->character * 3 + file->partner],
        g_Strings[STRING_DIFFICULTY_EASY + file->difficulty]);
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

static RESULT M_WriteUsers(
    WRITER *const writer, const REPLAY_FILE *const file,
    const REPLAY_CALENDAR *const calendar)
{
    WRITER text;
    Writer_OpenBuffer(&text, &g_HeapAllocator, nullptr);
    RESULT result = M_PrintInfo(&text, file, calendar);
    size_t size;
    const size_t length = Writer_Tell(&text);
    char *const info = (char *)Writer_TakeBuffer(&text, &size);
    Result_Ignore(Writer_Close(&text));
    if (IS_OK(result)) {
        result = M_WriteUser(writer, 0, info, length);
    }
    Allocator_Free(&g_HeapAllocator, info, size);
    MUST(result);
    const char *const comment = g_Strings[STRING_REPLAY_COMMENT];
    return M_WriteUser(writer, 1, comment, strlen(comment));
}

static RESULT M_WritePacked(
    WRITER *const writer, const REPLAY_FILE *const file,
    const REPLAY_CALENDAR *const calendar)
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
    return M_WriteUsers(writer, file, calendar);
}

static RESULT M_Write(
    WRITER *const writer, const REPLAY_FILE *const file,
    const REPLAY_CALENDAR *const calendar)
{
    REPLAY_FILE copy = {};
    RESULT result = M_CopyBody(file, &copy);
    if (IS_OK(result)) {
        result = M_WritePacked(writer, &copy, calendar);
    }
    if (copy.body != nullptr) {
        Allocator_Free(&g_HeapAllocator, copy.body, copy.body_size);
    }
    return result;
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
    return M_Write(writer, file, nullptr);
}

void Replay_GetCalendar(const int64_t value, REPLAY_CALENDAR *const out)
{
    memset(out, 0, sizeof(*out));
    const time_t timestamp = (time_t)value;
    if ((int64_t)timestamp != value) {
        return;
    }
    const struct tm *const date = localtime(&timestamp);
    if (date == nullptr || date->tm_mon < 0 || date->tm_mon >= 12
        || date->tm_mday < 1 || date->tm_mday > 31 || date->tm_hour < 0
        || date->tm_hour >= 24 || date->tm_min < 0 || date->tm_min >= 60) {
        return;
    }
    out->valid = true;
    out->year = date->tm_year % 100;
    out->month = date->tm_mon + 1;
    out->day = date->tm_mday;
    out->hour = date->tm_hour;
    out->minute = date->tm_min;
}

static uint32_t M_GetU32(const uint8_t *const data, const size_t at)
{
    return (uint32_t)data[at] | (uint32_t)data[at + 1] << 8
        | (uint32_t)data[at + 2] << 16 | (uint32_t)data[at + 3] << 24;
}

static int32_t M_GetI32(const uint8_t *const data, const size_t at)
{
    const uint32_t bits = M_GetU32(data, at);
    int32_t value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static int32_t M_GetI16(const uint8_t *const data, const size_t at)
{
    const uint16_t bits = (uint16_t)(data[at] | data[at + 1] << 8);
    int16_t value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static void M_PutU32(uint8_t *const data, const size_t at, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        data[at + i] = (uint8_t)(value >> (i * 8));
    }
}

static void M_PutU16(uint8_t *const data, const size_t at, const uint16_t value)
{
    data[at] = (uint8_t)value;
    data[at + 1] = (uint8_t)(value >> 8);
}

static int32_t M_Wrap(const uint32_t bits)
{
    int32_t value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static RESULT M_ValidateGame(const REPLAY_GAME *const game)
{
    FAIL_IF(
        game == nullptr || game->flags == nullptr || game->config == nullptr
            || game->input_flags == nullptr || game->continue_menu == nullptr,
        "Replay requires a complete live Game view");
    return OK;
}

static void M_ClearSegments(M_RUNTIME_STAGE *const stage)
{
    M_SEGMENT *segment = stage->first;
    while (segment != nullptr) {
        M_SEGMENT *const next = segment->next;
        Mem_Free(segment);
        segment = next;
    }
    stage->first = nullptr;
    stage->last = nullptr;
}

static void M_AppendSegment(M_RUNTIME_STAGE *const stage)
{
    M_SEGMENT *const segment = Mem_AllocZ(sizeof(*segment));
    if (stage->last != nullptr) {
        stage->last->next = segment;
    } else {
        stage->first = segment;
    }
    stage->last = segment;
}

static void M_AppendEvent(
    M_RUNTIME_STAGE *const stage, const uint16_t word, const uint16_t pressed,
    const uint16_t released)
{
    M_SEGMENT *const segment = stage->last;
    const size_t at = (size_t)segment->event_count * REPLAY_INPUT_SIZE;
    M_PutU16(segment->events, at, word);
    M_PutU16(segment->events, at + 2, pressed);
    M_PutU16(segment->events, at + 4, released);
    segment->event_count++;
    if (segment->event_count >= M_SEGMENT_EVENT_COUNT) {
        M_AppendSegment(stage);
    }
}

static void M_Snapshot(uint8_t *const record)
{
    M_PutU32(record, M_STAGE_SCORE, (uint32_t)g_Session->score.value);
    M_PutU16(record, M_STAGE_POWER, (uint16_t)g_Session->player.power);
    const int32_t point = g_Session->point.value / 100;
    M_PutU32(record, M_STAGE_POINT, (uint32_t)(point - point % 10));
    M_PutU16(record, M_STAGE_LIVES, (uint16_t)g_Session->player.lives);
    M_PutU16(record, M_STAGE_FRAGMENTS, (uint16_t)g_Session->player.fragments);
    M_PutU32(record, M_STAGE_RANK, (uint32_t)g_Session->rank);
    M_PutU32(record, M_STAGE_CONTINUES, (uint32_t)g_Session->player.continues);
    M_PutU32(record, M_STAGE_GRAZE, (uint32_t)g_Session->graze);
}

static void M_CreateStage(
    const int32_t number, const bool new_run, const bool first)
{
    M_RUNTIME_STAGE *const stage = &m_Runtime.stages[number];
    Mem_Free(stage->record);
    stage->record = Mem_AllocZ(REPLAY_STAGE_RECORD_SIZE);
    M_PutU16(stage->record, M_STAGE_NUMBER, (uint16_t)number);
    M_PutU16(stage->record, M_STAGE_SEED, g_Random->seed);
    Random_ResetGenerated();
    M_PutU32(stage->record, M_STAGE_NEW_RUN, new_run ? 1 : 0);
    if (first) {
        M_Snapshot(stage->record);
        for (uint32_t i = 0; i < 20; i++) {
            M_PutU32(stage->record, M_STAGE_KEYS + i * 4, i * 0xdeaddeadu);
        }
        M_AppendSegment(stage);
    }
}

// Puts the counters that every stage's record holds into session.
static void M_PutStageState(SESSION *const session, const uint8_t *const record)
{
    session->score.value = M_GetI32(record, M_STAGE_SCORE);
    session->player.power = M_GetI16(record, M_STAGE_POWER);
    if (session->player.power > session->player.power_max) {
        session->player.power = session->player.power_max;
    }
    session->point.value = M_Wrap(M_GetU32(record, M_STAGE_POINT) * 100u);
    session->player.lives = M_GetI16(record, M_STAGE_LIVES);
    session->rank = M_GetI32(record, M_STAGE_RANK);
    session->player.continues = M_GetI32(record, M_STAGE_CONTINUES);
    session->player.extends = M_GetI32(record, M_STAGE_EXTENDS);
}

static void M_RestoreStage(const int32_t number, const bool first)
{
    const REPLAY_STAGE *const recorded = &m_Runtime.file->stages[number];
    const uint8_t *const record = recorded->record;
    M_RUNTIME_STAGE *const stage = &m_Runtime.stages[number];
    stage->event_cursor = 0;
    stage->sample_cursor = (size_t)(recorded->fps - m_Runtime.file->body);
    Random_Seed(recorded->rng_seed);
    SESSION state = *g_Session;
    if (first) {
        state.run.character = m_Runtime.file->character;
        state.run.partner = m_Runtime.file->partner;
        state.run.difficulty = m_Runtime.file->difficulty;
    }
    M_PutStageState(&state, record);
    if (first) {
        state.player.fragments = M_GetI16(record, M_STAGE_FRAGMENTS);
        state.graze = M_GetI32(record, M_STAGE_GRAZE);
    }
    Session_Restore(&state);
}

static CHAIN_STATUS M_RecordFrame(void *const arg)
{
    if (m_Runtime.game == nullptr) {
        return CHAIN_CONTINUE;
    }
    Buttons_TakeLive((*m_Runtime.game->input_flags & 0x200) != 0);
    M_RUNTIME_STAGE *const stage = &m_Runtime.stages[m_Replay.stage];
    if (m_Replay.frame % M_FPS_INTERVAL == 0) {
        const double rounded = (double)g_FrameTiming->fps + 0.5;
        const uint8_t sample =
            rounded >= M_FPS_LIMIT ? M_FPS_MAX : (uint8_t)(int32_t)rounded;
        M_SEGMENT *const segment = stage->last;
        segment->samples[segment->sample_count++] = sample;
    }
    M_AppendEvent(
        stage, (uint16_t)g_PlayButtons->word, (uint16_t)g_PlayButtons->pressed,
        (uint16_t)g_PlayButtons->released);
    m_Replay.frame = M_Wrap((uint32_t)m_Replay.frame + 1u);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_PlayFrame(void *const arg)
{
    if (m_Runtime.game == nullptr) {
        return CHAIN_CONTINUE;
    }
    if (m_Replay.stage < 0) {
        Buttons_ClearPlayFrame();
    } else {
        M_RUNTIME_STAGE *const stage = &m_Runtime.stages[m_Replay.stage];
        const REPLAY_STAGE *const recorded =
            &m_Runtime.file->stages[m_Replay.stage];
        if (stage->event_cursor >= 0
            && stage->event_cursor < recorded->input_count) {
            const uint8_t *const event = recorded->inputs
                + (size_t)stage->event_cursor * REPLAY_INPUT_SIZE;
            const uint16_t word = (uint16_t)M_GetI16(event, 0);
            const uint16_t pressed = (uint16_t)M_GetI16(event, 2);
            const uint16_t released = (uint16_t)M_GetI16(event, 4);
            if (word == 0xffff && pressed == 0xffff && released == 0xffff) {
                m_Runtime.game->continue_menu();
                if (!m_Replay.active) {
                    return CHAIN_CONTINUE;
                }
            }
            Buttons_Play(word, pressed, released);
            // The samples may run on into the next stage's bytes; past the
            // body's end, the sample reads as 0.
            m_Replay.fps = stage->sample_cursor < m_Runtime.file->body_size
                ? m_Runtime.file->body[stage->sample_cursor]
                : 0;
            if (m_Replay.frame % M_FPS_INTERVAL == 0) {
                stage->sample_cursor++;
            }
        } else {
            Buttons_Play(0, 0, 0);
        }
        stage->event_cursor = M_Wrap((uint32_t)stage->event_cursor + 1u);
    }
    m_Replay.frame = M_Wrap((uint32_t)m_Replay.frame + 1u);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Pace(void *const arg)
{
    return m_Runtime.game != nullptr && (*m_Runtime.game->flags & 4) == 0
            && m_Replay.mode == REPLAY_PLAY
            && (g_Buttons->word & BUTTONS_MASK_skip) != 0
            && m_Replay.frame % M_SKIP_INTERVAL != 0
        ? CHAIN_RESTART
        : CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (m_Runtime.game != nullptr && (*m_Runtime.game->flags & 4) == 0
        && m_Replay.mode == REPLAY_PLAY) {
        uint32_t color = COLOR_WHITE;
        if (m_Replay.fps < M_FPS_LOW) {
            color = COLOR_ARGB(0xff, 0x50, 0x50, 0xff);
        } else if (m_Replay.fps < M_FPS_MEDIUM) {
            color = COLOR_ARGB(0xff, 0xa0, 0xa0, 0xff);
        }
        Ascii_SetColor(color);
        Ascii_AddFormat((VEC3) { 383, 450, 0 }, "%3d", m_Replay.fps);
        Ascii_SetColor(COLOR_WHITE);
    }
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    Replay_Discard();
}

RESULT Replay_Register(
    const REPLAY_MODE mode, const char *const path,
    const REPLAY_GAME *const game, const bool new_run)
{
    MUST(M_ValidateGame(game));
    const int32_t stage = g_Session->run.stage;
    FAIL_IF(
        stage < 0 || stage >= REPLAY_STAGE_SLOTS,
        "Replay stage is out of range");
    FAIL_IF(
        mode != REPLAY_RECORD && mode != REPLAY_PLAY, "Invalid replay mode");
    FAIL_IF(
        mode == REPLAY_PLAY && (path == nullptr || path[0] == 0),
        "Replay path is missing");
    if (m_Replay.active) {
        FAIL_IF(
            mode != m_Replay.mode, "Replay mode cannot change while active");
        FAIL_IF(
            mode == REPLAY_PLAY
                && m_Runtime.file->stages[stage].record == nullptr,
            "Replay lacks stage %d", stage);
        m_Runtime.game = game;
        if (mode == REPLAY_RECORD) {
            M_CreateStage(stage, new_run, false);
        } else {
            M_RestoreStage(stage, false);
        }
        return OK;
    }
    REPLAY_FILE *file = nullptr;
    if (mode == REPLAY_PLAY) {
        size_t size = 0;
        const uint8_t *const data = ReplayFiles_Find(path, &size);
        FAIL_IF(data == nullptr, "Replay is not cached: %s", path);
        READER reader;
        Reader_OpenBuffer(&reader, data, size, path);
        const RESULT result = Replay_Load(&reader, &file);
        Reader_Close(&reader);
        MUST(result);
        if (file->stages[stage].record == nullptr) {
            Replay_Free(file);
            return FAIL("Replay lacks stage %d", stage);
        }
    }
    m_Runtime.game = game;
    m_Runtime.file = file;
    m_Replay.active = true;
    m_Replay.mode = mode;
    m_Replay.stage = mode == REPLAY_RECORD ? stage : -1;
    if (mode == REPLAY_RECORD) {
        m_Replay.practice = g_Session->run.practice;
        m_Runtime.header[0xa] = m_Replay.practice ? 1 : 0;
        memcpy(m_Runtime.header + 0x18, game->config, REPLAY_CONFIG_SIZE);
        M_PutU32(m_Runtime.header, 0x5c, (uint32_t)g_Session->run.character);
        M_PutU32(m_Runtime.header, 0x60, (uint32_t)g_Session->run.partner);
        M_PutU32(m_Runtime.header, 0x64, (uint32_t)g_Session->run.difficulty);
        M_PutU32(m_Runtime.header, 0x6c, (uint32_t)g_Session->player.continues);
        M_CreateStage(stage, new_run, true);
    } else {
        memcpy(m_Runtime.header, file->body, M_SUMMARY_SIZE);
        memcpy(game->config, file->body + 0x18, REPLAY_CONFIG_SIZE);
        m_Replay.practice = (file->body[0xa] & 1) != 0;
        m_Replay.date = file->date;
        m_Replay.last_stage = file->last_stage;
        M_RestoreStage(stage, true);
    }
    m_Replay.character = M_GetI32(m_Runtime.header, 0x5c);
    m_Replay.partner = M_GetI32(m_Runtime.header, 0x60);
    m_Replay.difficulty = M_GetI32(m_Runtime.header, 0x64);
    m_Replay.slowdown = file != nullptr ? file->slowdown : 0;
    Chain_InitElem(
        &m_Runtime.calc, mode == REPLAY_RECORD ? M_RecordFrame : M_PlayFrame,
        nullptr);
    m_Runtime.calc.deleted = M_Deleted;
    Chain_InitElem(&m_Runtime.pacing, M_Pace, nullptr);
    Chain_InitElem(&m_Runtime.draw, M_Draw, nullptr);
    RESULT result = Chain_AddCalc(&m_Runtime.calc, M_CALC_PRIORITY);
    if (IS_OK(result)) {
        result = Chain_AddCalc(&m_Runtime.pacing, M_PACING_PRIORITY);
    }
    if (IS_OK(result)) {
        result = Chain_AddDraw(&m_Runtime.draw, M_DRAW_PRIORITY);
    }
    if (!IS_OK(result)) {
        Replay_Discard();
    }
    return result;
}

RESULT Replay_SetGame(const REPLAY_GAME *const game)
{
    if (game != nullptr) {
        MUST(M_ValidateGame(game));
    }
    m_Runtime.game = game;
    return OK;
}

static void M_PutMovement(
    PLAYER_MOVEMENT *const movement, const uint8_t *const record)
{
    const PLAYER_POINT pos = {
        .x = M_GetI32(record, M_STAGE_X),
        .y = M_GetI32(record, M_STAGE_Y),
    };
    const bool focused = M_GetU32(record, M_STAGE_FOCUS) != 0;
    const int32_t mode = M_GetI32(record, M_STAGE_OPTION_MODE);
    Player_RestoreMovement(movement, pos, focused, mode);
}

RESULT Replay_StartStage(PLAYER_MOVEMENT *const movement, const bool new_run)
{
    const int32_t number = g_Session->run.stage;
    FAIL_IF(
        !m_Replay.active || number < 0 || number >= REPLAY_STAGE_SLOTS,
        "Replay has no active stage");
    FAIL_IF(
        movement == nullptr || movement->shot_type == nullptr
            || movement->primary == nullptr,
        "Replay requires created Movement");
    Hook_Call(REPLAY_EVENT_STAGE_START, movement);
    const uint8_t *const record = m_Replay.mode == REPLAY_RECORD
        ? m_Runtime.stages[number].record
        : m_Runtime.file->stages[number].record;
    FAIL_IF(record == nullptr, "Replay lacks stage %d", number);
    // A stage clear turned the auxiliary elements off; the next stage's
    // segment turns them on again.
    Replay_SetAuxiliaryEnabled(true);
    Replay_SetPaused(true);
    if (m_Replay.mode == REPLAY_RECORD) {
        M_RUNTIME_STAGE *const stage = &m_Runtime.stages[number];
        M_ClearSegments(stage);
        M_AppendSegment(stage);
        if (!new_run) {
            M_Snapshot(stage->record);
        }
        M_PutU32(stage->record, M_STAGE_X, (uint32_t)movement->fixed_pos.x);
        M_PutU32(stage->record, M_STAGE_Y, (uint32_t)movement->fixed_pos.y);
        M_PutU32(
            stage->record, M_STAGE_EXTENDS,
            (uint32_t)g_Session->player.extends);
        M_PutU32(stage->record, M_STAGE_FOCUS, movement->focused ? 1 : 0);
        M_PutU32(stage->record, M_STAGE_OPTION_MODE, (uint32_t)movement->mode);
    } else {
        M_PutMovement(movement, record);
    }
    m_Replay.stage = number;
    m_Replay.frame = 0;
    return OK;
}

void Replay_PutStage(
    const REPLAY_FILE *const file, PLAYER_MOVEMENT *const movement)
{
    const int32_t number = g_Session->run.stage;
    if (number < 0 || number >= REPLAY_STAGE_SLOTS) {
        return;
    }
    const REPLAY_STAGE *const stage = &file->stages[number];
    const uint8_t *const record = stage->record;
    if (record == nullptr) {
        return;
    }
    SESSION session = *g_Session;
    M_PutStageState(&session, record);
    Session_Restore(&session);
    Random_Seed(stage->rng_seed);
    M_PutMovement(movement, record);
}

uint8_t *Replay_GetRecordingStage(void)
{
    if (!m_Replay.active || m_Replay.mode != REPLAY_RECORD
        || m_Replay.stage < 0) {
        return nullptr;
    }
    return m_Runtime.stages[m_Replay.stage].record;
}

const uint8_t *Replay_GetReplayedStage(void)
{
    if (!m_Replay.active || m_Replay.mode != REPLAY_PLAY
        || m_Replay.stage < 0) {
        return nullptr;
    }
    return m_Runtime.file->stages[m_Replay.stage].record;
}

void Replay_SetPaused(const bool paused)
{
    m_Runtime.calc.disabled = paused;
    m_Runtime.pacing.disabled = paused;
}

void Replay_Step(void)
{
    if (m_Replay.active && !m_Runtime.calc.disabled) {
        m_Runtime.calc.callback(m_Runtime.calc.arg);
    }
}

void Replay_SetAuxiliaryEnabled(const bool enabled)
{
    m_Runtime.pacing.disabled = !enabled;
    m_Runtime.draw.disabled = !enabled;
}

void Replay_StopRecording(void)
{
    if (m_Replay.active && m_Replay.mode == REPLAY_RECORD) {
        m_Runtime.calc.disabled = true;
    }
}

void Replay_PrepareSave(const int64_t date, const int32_t completion)
{
    if (m_Replay.active) {
        m_Replay.date = date;
        m_Replay.last_stage = completion != 0
            ? M_Wrap((uint32_t)completion + 7u)
            : g_Session->run.stage;
    }
}

RESULT Replay_Save(WRITER *const writer, const REPLAY_SAVE_INFO *const info)
{
    FAIL_IF(
        !m_Replay.active || m_Replay.mode != REPLAY_RECORD,
        "Replay has no recording to save");
    FAIL_IF(
        writer == nullptr || info == nullptr || info->name == nullptr,
        "Replay save arguments are missing");
    const char *const name = info->name;
    char *encoded = nullptr;
    MUST(Cp932_Encode(name, strlen(name), &encoded));
    const size_t name_size = strlen(encoded);
    Mem_Free(encoded);
    FAIL_IF(name_size > M_NAME_SIZE, "Replay name exceeds eight CP932 bytes");
    if (!m_Replay.saved && info->continued) {
        M_AppendEvent(
            &m_Runtime.stages[m_Replay.stage], 0xffff, 0xffff, 0xffff);
    }
    int32_t count = 0;
    WRITER body;
    Writer_OpenBuffer(&body, &g_HeapAllocator, nullptr);
    Writer_WriteBytes(&body, m_Runtime.header, M_SUMMARY_SIZE);
    for (int32_t i = 0; i < REPLAY_STAGE_SLOTS; i++) {
        M_RUNTIME_STAGE *const stage = &m_Runtime.stages[i];
        if (stage->record == nullptr) {
            continue;
        }
        count++;
        if (!m_Replay.saved) {
            uint32_t events = M_GetU32(stage->record, M_STAGE_EVENTS);
            uint32_t bytes = 0;
            for (const M_SEGMENT *segment = stage->first; segment != nullptr;
                 segment = segment->next) {
                events += (uint32_t)segment->event_count;
                bytes += (uint32_t)(segment->event_count * REPLAY_INPUT_SIZE
                                    + segment->sample_count);
            }
            M_PutU32(stage->record, M_STAGE_EVENTS, events);
            M_PutU32(stage->record, M_STAGE_BYTES, bytes);
        }
        Writer_WriteBytes(&body, stage->record, REPLAY_STAGE_RECORD_SIZE);
        for (const M_SEGMENT *segment = stage->first; segment != nullptr;
             segment = segment->next) {
            Writer_WriteBytes(
                &body, segment->events,
                (size_t)segment->event_count * REPLAY_INPUT_SIZE);
        }
        for (const M_SEGMENT *segment = stage->first; segment != nullptr;
             segment = segment->next) {
            Writer_WriteBytes(
                &body, segment->samples, (size_t)segment->sample_count);
        }
    }
    Writer_Seek(&body, 0x58);
    Writer_WriteI32(&body, count);
    REPLAY_FILE file = {};
    file.header[0xb] = 1;
    snprintf(file.name, sizeof(file.name), "%s", name);
    file.date = m_Replay.date;
    file.score = g_Session->score.value;
    const float progress =
        (float)(g_FrameTiming->elapsed / g_FrameTiming->limit);
    file.slowdown = (float)(100.0 - progress * 100.0);
    m_Replay.slowdown = file.slowdown;
    file.character = M_GetI32(m_Runtime.header, 0x5c);
    file.partner = M_GetI32(m_Runtime.header, 0x60);
    file.difficulty = M_GetI32(m_Runtime.header, 0x64);
    file.last_stage = m_Replay.last_stage;
    file.score_digit = M_GetI32(m_Runtime.header, 0x6c);
    file.config_flags = M_GetU32(m_Runtime.header, 0x50);
    file.body = Writer_TakeBuffer(&body, &file.body_size);
    Result_Ignore(Writer_Close(&body));
    const RESULT result = M_Write(writer, &file, info->calendar);
    Allocator_Free(&g_HeapAllocator, file.body, file.body_size);
    m_Replay.saved = true;
    return result;
}

void Replay_Discard(void)
{
    if (m_Runtime.discarding) {
        return;
    }
    m_Runtime.discarding = true;
    Chain_Remove(&m_Runtime.calc);
    Chain_Remove(&m_Runtime.pacing);
    Chain_Remove(&m_Runtime.draw);
    for (int32_t i = 0; i < REPLAY_STAGE_SLOTS; i++) {
        M_ClearSegments(&m_Runtime.stages[i]);
        Mem_Free(m_Runtime.stages[i].record);
    }
    Replay_Free(m_Runtime.file);
    memset(&m_Runtime, 0, sizeof(m_Runtime));
    memset(&m_Replay, 0, sizeof(m_Replay));
}
