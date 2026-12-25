#include "th10/replay.h"

#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/frame_timer.h"
#include "th10/player.h"
#include "th10/session.h"
#include "th10/settings.h"
#include "th10/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "stg/chain.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define M_MAGIC 0x72303174 // "t10r"
#define M_VERSION 5
#define M_HEADER_SIZE 0x24
#define M_SUMMARY_SIZE 0x64
#define M_NAME_BYTES 0xc
#define M_NAME_SIZE 8 // the CP932 bytes that the save stores
#define M_STAGE_INDEX_LIMIT 8
#define M_STAGE_INDEX_CAP 6
#define M_LAST_MAIN_STAGE 6
#define M_CLEARED_STAGE 8
#define M_INPUT_CAPACITY 0x100
#define M_USER_MAGIC 0x52455355 // "USER"
#define M_USER_HEADER_SIZE 0xc
#define M_USER_INFO 0
#define M_USER_COMMENT 1

// Hold the offsets of the plain header's fields in REPLAY_FILE.header,
// which starts after the version.
#define M_HEADER_PACKED_END 0x6
#define M_HEADER_CAPACITY 0xa

// Hold the calc priority of recording, the calcs between frame rate
// samples and the rate that each sample stores.
#define M_RECORD_PRIORITY 11
#define M_FPS_FRAMES 30
#define M_RECORD_FPS 60

// Hold the calc priorities of playback and of its fast-forward, the calcs
// that a frame runs while skip is held, and the draw priority of the
// recorded frame rate, where it shows and the rates below which it turns
// red and pale.
#define M_PLAY_PRIORITY 11
#define M_SKIP_PRIORITY 27
#define M_SKIP_CALCS 4
#define M_FPS_DRAW_PRIORITY 5
#define M_FPS_LOW 30
#define M_FPS_FAIR 50

// Hold the offsets of the summary's fields.
#define M_SUMMARY_DATE 0xc
#define M_SUMMARY_CONFIG 0x14
#define M_CONFIG_SIZE 0x34
#define M_CONFIG_FLAGS 0x30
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
#define M_STAGE_POWER 0x10
#define M_STAGE_FAITH 0x14
#define M_STAGE_FAITH_GAUGE 0x18
#define M_STAGE_LIVES 0x1c
#define M_STAGE_RANK 0x20
#define M_STAGE_PLAYER_POS 0x24
#define M_STAGE_PLAYER_HISTORY 0x2c
#define M_STAGE_OPTIONS 0x134
#define M_STAGE_CONTINUES 0x1b4
#define M_STAGE_EXTENDS 0x1b8
#define M_STAGE_FOCUSED 0x1bc
#define M_POINT_SIZE 8 // x and y, each an int32_t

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
    const size_t flags_at = M_SUMMARY_CONFIG + M_CONFIG_FLAGS;
    file->config_flags = (uint32_t)M_I32At(body, flags_at);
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
                || input_count < 0,
            "replay stage %d reaches past the data", number);
        REPLAY_STAGE *const stage = &file->stages[number];
        uint16_t seed = 0;
        memcpy(&seed, body + at + M_STAGE_RNG_SEED, sizeof(seed));
        stage->rng_seed = seed;
        stage->score = M_I32At(body, at + M_STAGE_SCORE);
        stage->continues = M_I32At(body, at + M_STAGE_CONTINUES);
        stage->record = body + at;
        stage->inputs = body + data_at;
        stage->data_size = (size_t)data_size;
        stage->input_count = input_count;
        const size_t inputs_size =
            MIN((size_t)input_count * REPLAY_INPUT_SIZE, (size_t)data_size);
        stage->fps = stage->inputs + inputs_size;
        stage->fps_count = data_size - (int32_t)inputs_size;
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

static void M_PutI32(uint8_t *const data, const size_t at, const int32_t value)
{
    memcpy(data + at, &value, sizeof(value));
}

static PLAYER_POINT M_PointAt(const uint8_t *const data, const size_t at)
{
    return (PLAYER_POINT) { M_I32At(data, at), M_I32At(data, at + 4) };
}

static void M_PutPoint(
    uint8_t *const data, const size_t at, const PLAYER_POINT point)
{
    M_PutI32(data, at, point.x);
    M_PutI32(data, at + 4, point.y);
}

// Keeps the player's state at the stage start in a stage record.
static void M_PutPlayer(uint8_t *const record)
{
    PLAYER_SNAPSHOT snapshot;
    Player_TakeSnapshot(&snapshot);
    M_PutPoint(record, M_STAGE_PLAYER_POS, snapshot.pos);
    for (size_t i = 0; i < PLAYER_HISTORY_COUNT; i++) {
        M_PutPoint(
            record, M_STAGE_PLAYER_HISTORY + i * M_POINT_SIZE,
            snapshot.history[i]);
    }
    for (size_t i = 0; i < PLAYER_OPTION_POINTS * PLAYER_OPTION_COUNT; i++) {
        const PLAYER_POINT point =
            snapshot.options[i / PLAYER_OPTION_COUNT][i % PLAYER_OPTION_COUNT];
        M_PutPoint(record, M_STAGE_OPTIONS + i * M_POINT_SIZE, point);
    }
    M_PutI32(record, M_STAGE_FOCUSED, snapshot.focused);
}

// Puts the player back to its state at the stage start in a stage record.
static void M_RestorePlayer(const uint8_t *const record)
{
    PLAYER_SNAPSHOT snapshot;
    snapshot.pos = M_PointAt(record, M_STAGE_PLAYER_POS);
    for (size_t i = 0; i < PLAYER_HISTORY_COUNT; i++) {
        snapshot.history[i] =
            M_PointAt(record, M_STAGE_PLAYER_HISTORY + i * M_POINT_SIZE);
    }
    for (size_t i = 0; i < PLAYER_OPTION_POINTS * PLAYER_OPTION_COUNT; i++) {
        const PLAYER_POINT point =
            M_PointAt(record, M_STAGE_OPTIONS + i * M_POINT_SIZE);
        snapshot.options[i / PLAYER_OPTION_COUNT][i % PLAYER_OPTION_COUNT] =
            point;
    }
    snapshot.focused = M_I32At(record, M_STAGE_FOCUSED) != 0;
    Player_RestoreSnapshot(&snapshot);
}

// Finds the first and last stage numbers of the stage records in the body
// of file, as the original's save counts them from the stages it holds. A
// first stage of 0 stays unset, as in the original.
static void M_FindStageRange(
    const REPLAY_FILE *const file, int32_t *const first, int32_t *const last)
{
    *first = 0;
    *last = 0;
    const int32_t count = M_I32At(file->body, M_SUMMARY_STAGE_COUNT);
    size_t at = M_SUMMARY_SIZE;
    for (int32_t i = 0; i < count; i++) {
        if (file->body_size - at < REPLAY_STAGE_RECORD_SIZE) {
            return;
        }
        int16_t number = 0;
        memcpy(&number, file->body + at, sizeof(number));
        if (*first == 0) {
            *first = number;
        }
        *last = number;
        const int32_t data_size = M_I32At(file->body, at + M_STAGE_DATA_SIZE);
        const size_t data_at = at + REPLAY_STAGE_RECORD_SIZE;
        if (data_size < 0 || (size_t)data_size > file->body_size - data_at) {
            return;
        }
        at = data_at + (size_t)data_size;
    }
}

// Appends the stage line of the run's info: the stages held, or the clear.
static void M_PrintStages(
    WRITER *const text, const REPLAY_FILE *const file, const int32_t first,
    const int32_t last)
{
    char line[64];
    const bool cleared =
        M_I32At(file->body, M_SUMMARY_LAST_STAGE) >= M_CLEARED_STAGE;
    if (cleared && first == STAGE_EXTRA) {
        snprintf(line, sizeof(line), "Extra Stage Clear\r\n");
    } else if (cleared) {
        snprintf(line, sizeof(line), "Stage All Clear\r\n");
    } else if (first == last && first == STAGE_EXTRA) {
        snprintf(line, sizeof(line), "Extra Stage\r\n");
    } else if (first == last) {
        snprintf(line, sizeof(line), "Stage %d\r\n", first);
    } else {
        snprintf(line, sizeof(line), "Stage %d ～ %d\r\n", first, last);
    }
    Writer_WriteBytes(text, line, strlen(line));
}

// Writes the run's info, the text of the first "USER" section, in UTF-8.
static RESULT M_PrintInfo(WRITER *const text, const REPLAY_FILE *const file)
{
    const uint8_t *const body = file->body;
    const int32_t character = M_I32At(body, M_SUMMARY_CHARACTER);
    const int32_t shot_type = M_I32At(body, M_SUMMARY_SHOT_TYPE);
    const int32_t difficulty = M_I32At(body, M_SUMMARY_DIFFICULTY);
    FAIL_IF(
        character < 0 || character >= CHARACTER_COUNT || shot_type < 0
            || shot_type >= SHOT_TYPE_COUNT,
        "replay shot type %d of character %d is out of range", shot_type,
        character);
    FAIL_IF(
        difficulty < 0 || difficulty >= DIFFICULTY_COUNT,
        "replay difficulty %d is out of range", difficulty);
    const uint8_t *const end = memchr(body, 0, M_NAME_BYTES);
    const size_t length = end != nullptr ? (size_t)(end - body) : M_NAME_BYTES;
    char *name = nullptr;
    MUST(Cp932_Decode((const char *)body, length, &name), "replay name");
    const time_t date = (uint32_t)M_I32At(body, M_SUMMARY_DATE);
    const struct tm *const local = localtime(&date);
    float slowdown = 0.0f;
    memcpy(&slowdown, body + M_SUMMARY_SLOWDOWN, sizeof(slowdown));
    char line[256];
    snprintf(
        line, sizeof(line),
        "東方風神録 リプレイファイル情報\r\n"
        "Version 1.00a\r\n"
        "Name %s\r\n"
        "Date %.2d/%.2d/%.2d %.2d:%.2d\r\n"
        "Chara %s\r\n"
        "Rank %s\r\n",
        name, local != nullptr ? local->tm_year % 100 : 0,
        local != nullptr ? local->tm_mon + 1 : 0,
        local != nullptr ? local->tm_mday : 0,
        local != nullptr ? local->tm_hour : 0,
        local != nullptr ? local->tm_min : 0,
        g_Strings
            [STRING_SHOT_TYPE_REIMU_A + character * SHOT_TYPE_COUNT
             + shot_type],
        g_Strings[STRING_DIFFICULTY_EASY + difficulty]);
    Mem_Free(name);
    Writer_WriteBytes(text, line, strlen(line));
    int32_t first = 0;
    int32_t last = 0;
    M_FindStageRange(file, &first, &last);
    M_PrintStages(text, file, first, last);
    snprintf(
        line, sizeof(line), "Score %d\r\nSlow Rate %2.2f\r\n",
        M_I32At(body, M_SUMMARY_SCORE), (double)slowdown);
    Writer_WriteBytes(text, line, strlen(line));
    return OK;
}

// Writes a "USER" section of kind holding the CP932 form of utf8 and a
// NUL, padded with zeros to whole words.
static RESULT M_WriteUser(
    WRITER *const writer, const uint8_t kind, const char *const utf8,
    const size_t size)
{
    char *text = nullptr;
    MUST(Cp932_Encode(utf8, size, &text), "replay user section");
    const size_t length = strlen(text);
    const size_t used = M_USER_HEADER_SIZE + length + 1;
    const size_t padded = (used + 3) & ~(size_t)3;
    Writer_WriteU32(writer, M_USER_MAGIC);
    Writer_WriteU32(writer, (uint32_t)padded);
    Writer_WriteU8(writer, kind);
    Writer_WriteBytes(writer, (const uint8_t[3]) {}, 3);
    Writer_WriteBytes(writer, text, length);
    for (size_t i = used - 1; i < padded; i++) {
        Writer_WriteU8(writer, 0);
    }
    Mem_Free(text);
    return OK;
}

static RESULT M_WriteUsers(WRITER *const writer, const REPLAY_FILE *const file)
{
    WRITER text;
    Writer_OpenBuffer(&text, &g_HeapAllocator, "replay info");
    RESULT result = M_PrintInfo(&text, file);
    size_t size = 0;
    const size_t length = Writer_Tell(&text);
    char *const info = (char *)Writer_TakeBuffer(&text, &size);
    Result_Ignore(Writer_Close(&text));
    if (IS_OK(result)) {
        result = M_WriteUser(writer, M_USER_INFO, info, length);
    }
    Allocator_Free(&g_HeapAllocator, info, size);
    MUST(result);
    const char *const comment = "コメントを書けます";
    return M_WriteUser(writer, M_USER_COMMENT, comment, strlen(comment));
}

RESULT Replay_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    FAIL_IF(
        file->body_size < M_SUMMARY_SIZE || file->body_size > INT32_MAX,
        "replay body has %zu bytes", file->body_size);
    WRITER packer;
    Writer_OpenBuffer(&packer, &g_HeapAllocator, "replay body");
    Lzss_Encode(file->body, file->body_size, &packer);
    size_t capacity = 0;
    const size_t packed_size = Writer_Tell(&packer);
    uint8_t *const packed = Writer_TakeBuffer(&packer, &capacity);
    Result_Ignore(Writer_Close(&packer));
    uint8_t *const sealed = Allocator_Alloc(&g_HeapAllocator, capacity);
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
    uint8_t header[sizeof(file->header)];
    memcpy(header, file->header, sizeof(header));
    M_PutI32(
        header, M_HEADER_PACKED_END, (int32_t)(packed_size + M_HEADER_SIZE));
    Writer_WriteU32(writer, M_MAGIC);
    Writer_WriteU16(writer, M_VERSION);
    Writer_WriteBytes(writer, header, sizeof(header));
    Writer_WriteU32(writer, (uint32_t)packed_size);
    Writer_WriteU32(writer, (uint32_t)file->body_size);
    Writer_WriteBytes(writer, data, packed_size);
    Allocator_Free(&g_HeapAllocator, packed, capacity);
    Allocator_Free(&g_HeapAllocator, sealed, capacity);
    MUST(M_WriteUsers(writer, file));
    return Writer_Result(writer);
}

// Holds a stage being recorded: its record, then its input records and
// frame rate samples, which the original keeps in pages and writes in
// this order.
typedef struct {
    uint8_t record[REPLAY_STAGE_RECORD_SIZE];
    uint8_t *inputs;
    int32_t input_count;
    int32_t input_capacity;
    uint8_t *fps;
    int32_t fps_count;
    int32_t fps_capacity;
} M_STAGE;

// Which stage's inputs a recording or a playback takes. A stage records
// the calcs after its clear until the next stage's calc 30, where the
// original's Replay::FinishStage (0x0042A450) moves the replay on, so a
// next stage records into the cleared one, or plays the inputs left in
// it, until then. The port moves on at Replay_StartStage, which the
// gameplay calc runs in that same calc, ahead of the replay's calc: from
// the registration until then the inputs go on in the cleared stage and
// the frame, which paces the frame rate samples and skip, counts on from
// it, as the original's do; the switch's calc takes the next stage's
// first input.
typedef enum {
    M_INPUTS_NONE, // no stage takes inputs: playback releases the buttons
    M_INPUTS_CLEARED, // the cleared stage's last inputs go on
    M_INPUTS_STAGE, // the stage's own inputs, from its start
} M_INPUTS;

typedef struct {
    M_STAGE *stages[REPLAY_STAGE_SLOTS];
    uint8_t summary[M_SUMMARY_SIZE];
    M_INPUTS inputs;
    int32_t slot; // the stage whose inputs are recorded, but with none
    int32_t frame; // the calcs since the last stage started
    CHAIN_ELEM calc;
} M_RECORDING;

static M_RECORDING *m_Recording;

// Holds the original's default pad buttons of shoot, bomb, focus, menu,
// the four directions and skip.
static const int16_t m_PadButtons[] = { 0, 1, 2, 3, -1, -1, -1, -1, 4 };

static void *M_Grow(
    void *const items, int32_t *const capacity, const int32_t count,
    const size_t size)
{
    if (*capacity >= count) {
        return items;
    }
    *capacity = count <= INT32_MAX / 2 ? count * 2 : count;
    return Mem_ReallocArr(items, (size_t)*capacity, size);
}

// Writes the original's configuration block, which the summary mirrors,
// from the settings. The port has no window or frame skip setting: it
// stores a window and no skip.
static void M_BuildConfig(uint8_t *const out)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "replay config");
    Writer_WriteU32(&writer, 0x100003); // version
    for (size_t i = 0; i < ARRAY_SIZE(m_PadButtons); i++) {
        Writer_WriteI16(&writer, m_PadButtons[i]);
    }
    Writer_WriteU16(&writer, 600); // pad threshold x
    Writer_WriteU16(&writer, 600); // pad threshold y
    Writer_WriteU8(&writer, (uint8_t)g_Settings->color);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->music);
    Writer_WriteU8(&writer, g_Settings->sound ? 1 : 0);
    Writer_WriteU8(&writer, 1); // windowed
    Writer_WriteU8(&writer, 0); // frame skip
    Writer_WriteU8(&writer, 2); // unknown, the default
    Writer_WriteU8(&writer, (uint8_t)g_Settings->bgm_volume);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->se_volume);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->hints);
    for (int32_t i = 0; i < 13; i++) {
        Writer_WriteU8(&writer, 0);
    }
    Writer_WriteU32(&writer, 0x100); // flags
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    memcpy(out, data, M_CONFIG_SIZE);
    Allocator_Free(&g_HeapAllocator, data, size);
}

static void M_FreeStage(M_STAGE *const stage)
{
    if (stage == nullptr) {
        return;
    }
    Mem_Free(stage->inputs);
    Mem_Free(stage->fps);
    Mem_Free(stage);
}

static void M_Deleted(void *const arg)
{
    M_RECORDING *const recording = arg;
    for (int32_t i = 0; i < REPLAY_STAGE_SLOTS; i++) {
        M_FreeStage(recording->stages[i]);
    }
    Mem_Free(recording);
    m_Recording = nullptr;
}

static CHAIN_STATUS M_Record(void *const arg)
{
    M_RECORDING *const recording = arg;
    Buttons_TakeLive();
    if (recording->inputs == M_INPUTS_NONE) {
        return CHAIN_CONTINUE;
    }
    M_STAGE *const stage = recording->stages[recording->slot];
    if (recording->frame % M_FPS_FRAMES == 0) {
        stage->fps =
            M_Grow(stage->fps, &stage->fps_capacity, stage->fps_count + 1, 1);
        stage->fps[stage->fps_count++] = M_RECORD_FPS;
    }
    stage->inputs = M_Grow(
        stage->inputs, &stage->input_capacity, stage->input_count + 1,
        REPLAY_INPUT_SIZE);
    const uint16_t input[] = {
        g_PlayButtons->word,
        g_PlayButtons->pressed,
        g_PlayButtons->released,
    };
    memcpy(
        stage->inputs + (size_t)stage->input_count * REPLAY_INPUT_SIZE, input,
        REPLAY_INPUT_SIZE);
    stage->input_count++;
    recording->frame++;
    return CHAIN_CONTINUE;
}

// Starts the recording: the run's choices and the configuration in the
// summary.
static RESULT M_StartRecording(void)
{
    M_RECORDING *const recording = Mem_AllocZ(sizeof(M_RECORDING));
    uint8_t *const summary = recording->summary;
    M_BuildConfig(summary + M_SUMMARY_CONFIG);
    M_PutI32(summary, M_SUMMARY_CHARACTER, g_Session->run.character);
    M_PutI32(summary, M_SUMMARY_SHOT_TYPE, g_Session->run.shot_type);
    M_PutI32(summary, M_SUMMARY_DIFFICULTY, g_Session->run.difficulty);
    M_PutI32(summary, M_SUMMARY_CONTINUES, g_Session->player.continues);
    Chain_InitElem(&recording->calc, M_Record, recording);
    recording->calc.deleted = M_Deleted;
    m_Recording = recording;
    return Chain_AddCalc(&recording->calc, M_RECORD_PRIORITY);
}

// Keeps the state of a new stage in the recording. A stage reached by a
// clear records on into the cleared stage until it starts; stage_cleared
// holds only then, as M_PlayStage tells.
static RESULT M_RecordStage(void)
{
    const int32_t slot = g_Session->run.stage;
    FAIL_IF(slot < 0 || slot >= REPLAY_STAGE_SLOTS, "no replay stage %d", slot);
    M_RECORDING *const recording = m_Recording;
    const bool cleared = g_Session->run.stage_cleared;
    ASSERT(!cleared || recording->inputs == M_INPUTS_STAGE);
    recording->inputs = cleared ? M_INPUTS_CLEARED : M_INPUTS_NONE;
    M_FreeStage(recording->stages[slot]);
    M_STAGE *const stage = Mem_AllocZ(sizeof(M_STAGE));
    recording->stages[slot] = stage;
    const int16_t number = (int16_t)slot;
    memcpy(stage->record, &number, sizeof(number));
    memcpy(stage->record + M_STAGE_RNG_SEED, &g_Random->seed, sizeof(uint16_t));
    Random_ResetGenerated();
    return OK;
}

// Starts the stage's inputs in the recording.
static void M_StartRecordedStage(M_RECORDING *const recording)
{
    recording->inputs = M_INPUTS_STAGE;
    recording->slot = g_Session->run.stage;
    M_STAGE *const stage = recording->stages[recording->slot];
    stage->input_count = 0;
    stage->fps_count = 0;
    uint8_t *const record = stage->record;
    M_PutI32(record, M_STAGE_SCORE, g_Session->score.value);
    memcpy(record + M_STAGE_POWER, &g_Session->player.power, sizeof(int16_t));
    M_PutI32(record, M_STAGE_FAITH, g_Session->faith.value);
    M_PutI32(record, M_STAGE_FAITH_GAUGE, g_Session->faith.gauge.current);
    M_PutI32(record, M_STAGE_LIVES, g_Session->player.lives);
    M_PutI32(record, M_STAGE_RANK, g_Session->rank);
    M_PutI32(record, M_STAGE_CONTINUES, g_Session->player.continues);
    M_PutI32(record, M_STAGE_EXTENDS, g_Session->player.extends);
    M_PutPlayer(record);
    recording->frame = 0;
}

// Holds a replay being played: its file and the stage whose inputs play.
typedef struct {
    REPLAY_FILE *file;
    M_INPUTS inputs;
    int32_t slot; // the stage whose inputs play, but with no stage
    int32_t frame; // the calcs since the playback or the last stage started
    int32_t cursor; // the next input record of the stage
    int32_t fps_cursor; // the frame rate sample shown
    uint8_t fps; // the recorded frame rate shown
    // Holds whether the game runs on the replay's configuration: only the
    // stage that started playback does, as each later stage's game takes
    // the game's own back (0x00417A60).
    bool replay_config;
    CHAIN_ELEM calc;
    CHAIN_ELEM skip;
    CHAIN_ELEM draw;
} M_PLAYBACK;

static M_PLAYBACK *m_Playback;

static const VEC3 m_FpsPos = { 383.0f, 450.0f, 0.0f };

static CHAIN_STATUS M_Play(void *const arg)
{
    M_PLAYBACK *const playback = arg;
    const REPLAY_STAGE *const stage = playback->inputs != M_INPUTS_NONE
        ? &playback->file->stages[playback->slot]
        : nullptr;
    if (stage != nullptr && playback->cursor < stage->input_count) {
        // The original reads on past the data; the port reads no buttons
        // there.
        uint16_t input[3] = {};
        const size_t at = (size_t)playback->cursor * REPLAY_INPUT_SIZE;
        if (at + REPLAY_INPUT_SIZE <= stage->data_size) {
            memcpy(input, stage->inputs + at, REPLAY_INPUT_SIZE);
        }
        Buttons_Play(input[0], input[1], input[2]);
        playback->cursor++;
        // The original reads on past the samples; the rate stays here.
        if (playback->fps_cursor < stage->fps_count) {
            playback->fps = stage->fps[playback->fps_cursor];
        }
        if (playback->frame % M_FPS_FRAMES == 0) {
            playback->fps_cursor++;
        }
    } else {
        Buttons_Play(0, 0, 0);
    }
    playback->frame++;
    return CHAIN_CONTINUE;
}

// Runs the chain again from its start on 3 calcs of 4 while skip is held.
// Neither this nor M_DrawFps runs before the stage plays: the original
// pauses both from a cleared stage's end until the next stage's 30th calc
// (0x00417C80, 0x0042A450).
static CHAIN_STATUS M_Skip(void *const arg)
{
    const M_PLAYBACK *const playback = arg;
    if (playback->inputs != M_INPUTS_STAGE) {
        return CHAIN_CONTINUE;
    }
    if ((g_Buttons->word & BUTTONS_MASK_skip) != 0
        && playback->frame % M_SKIP_CALCS != 0) {
        return CHAIN_RESTART;
    }
    return CHAIN_CONTINUE;
}

// Queues the recorded frame rate, colored by how low it is.
static CHAIN_STATUS M_DrawFps(void *const arg)
{
    const M_PLAYBACK *const playback = arg;
    if (playback->inputs != M_INPUTS_STAGE) {
        return CHAIN_CONTINUE;
    }
    if (playback->fps < M_FPS_LOW) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0x50, 0x50, 0xff));
    } else if (playback->fps < M_FPS_FAIR) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xa0, 0xa0, 0xff));
    }
    Ascii_AddFormat(m_FpsPos, "%3d", playback->fps);
    Ascii_SetColor(COLOR_WHITE);
    return CHAIN_CONTINUE;
}

static void M_PlaybackDeleted(void *const arg)
{
    M_PLAYBACK *const playback = arg;
    Chain_Remove(&playback->skip);
    Chain_Remove(&playback->draw);
    Replay_Free(playback->file);
    Mem_Free(playback);
    m_Playback = nullptr;
}

// Reads the replay kept for path and starts playing it.
static RESULT M_StartPlayback(const char *const path)
{
    FAIL_IF(path == nullptr, "replay path is missing");
    size_t size = 0;
    const uint8_t *const data = ReplayFiles_Find(path, &size);
    FAIL_IF(data == nullptr, "no replay is kept for %s", path);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    REPLAY_FILE *file = nullptr;
    const RESULT result = Replay_Load(&reader, &file);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    M_PLAYBACK *const playback = Mem_AllocZ(sizeof(M_PLAYBACK));
    playback->file = file;
    playback->inputs = M_INPUTS_NONE;
    playback->replay_config = true;
    Chain_InitElem(&playback->calc, M_Play, playback);
    playback->calc.deleted = M_PlaybackDeleted;
    Chain_InitElem(&playback->skip, M_Skip, playback);
    Chain_InitElem(&playback->draw, M_DrawFps, playback);
    m_Playback = playback;
    MUST(Chain_AddCalc(&playback->calc, M_PLAY_PRIORITY));
    MUST(Chain_AddCalc(&playback->skip, M_SKIP_PRIORITY));
    return Chain_AddDraw(&playback->draw, M_FPS_DRAW_PRIORITY);
}

// Puts the stage's state into session as the playback branch of
// Replay::BeginStage does (0x0042A6A0): the score, power, faith with the
// calcs left on its gauge, lives, rank, continues and the extends that the
// score gave. The caller seeds the RNG.
static void M_PutStageState(
    SESSION *const session, const REPLAY_STAGE *const stage)
{
    const uint8_t *const record = stage->record;
    session->score.value = stage->score;
    memcpy(&session->player.power, record + M_STAGE_POWER, sizeof(int16_t));
    session->faith.value = M_I32At(record, M_STAGE_FAITH);
    FrameTimer_Set(&session->faith.gauge, M_I32At(record, M_STAGE_FAITH_GAUGE));
    session->player.lives = M_I32At(record, M_STAGE_LIVES);
    session->rank = M_I32At(record, M_STAGE_RANK);
    session->player.continues = stage->continues;
    session->player.extends = M_I32At(record, M_STAGE_EXTENDS);
}

// Puts the state of the session's stage in the replay into the game. A
// stage reached by a clear plays the cleared stage's last inputs until it
// starts. stage_cleared holds only then: the gameplay scene clears it on
// every other start, a retry, a continue and a new run among them, and
// discards the playback with the stage, as the original's gameplay end
// clears the flag and frees its replay but on a next stage (0x00417C80).
static RESULT M_PlayStage(M_PLAYBACK *const playback)
{
    const bool cleared = g_Session->run.stage_cleared;
    ASSERT(!cleared || playback->inputs == M_INPUTS_STAGE);
    playback->inputs = cleared ? M_INPUTS_CLEARED : M_INPUTS_NONE;
    const int32_t number = g_Session->run.stage;
    FAIL_IF(
        number < 0 || number >= REPLAY_STAGE_SLOTS, "no replay stage %d",
        number);
    const REPLAY_FILE *const file = playback->file;
    const REPLAY_STAGE *const stage = &file->stages[number];
    FAIL_IF(stage->record == nullptr, "replay has no stage %d", number);
    SESSION session = *g_Session;
    session.run.character = file->character;
    session.run.shot_type = file->shot_type;
    session.run.difficulty = file->difficulty;
    M_PutStageState(&session, stage);
    Session_Restore(&session);
    Random_Seed(stage->rng_seed);
    return OK;
}

RESULT Replay_Register(const REPLAY_MODE mode, const char *const path)
{
    FAIL_IF(
        mode != REPLAY_RECORD && mode != REPLAY_PLAY, "unknown replay mode %d",
        mode);
    if (m_Recording == nullptr && m_Playback == nullptr) {
        Buttons_ClearPlay();
        MUST(mode == REPLAY_PLAY ? M_StartPlayback(path) : M_StartRecording());
    } else if (m_Playback != nullptr) {
        // Only a cleared stage registers again over playback: a replay
        // has no retry and leaves on its last life. The next stage's game
        // takes the game's configuration back (0x00417A60) and keeps the
        // replay manager.
        m_Playback->replay_config = false;
    }
    if (m_Playback != nullptr) {
        return M_PlayStage(m_Playback);
    }
    return M_RecordStage();
}

void Replay_PutStage(const REPLAY_FILE *const file)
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
    M_PutStageState(&session, stage);
    Session_Restore(&session);
    Random_Seed(stage->rng_seed);
    M_RestorePlayer(record);
}

bool Replay_ShowsPlayerFaithGauge(void)
{
    const M_PLAYBACK *const playback = m_Playback;
    if (playback == nullptr || !playback->replay_config) {
        return false;
    }
    const uint32_t flags = playback->file->config_flags;
    return (flags & REPLAY_CONFIG_PLAYER_FAITH_GAUGE) != 0;
}

void Replay_StartStage(void)
{
    Hook_Call(REPLAY_EVENT_STAGE_START, nullptr);
    if (m_Recording != nullptr) {
        M_StartRecordedStage(m_Recording);
        return;
    }
    M_PLAYBACK *const playback = m_Playback;
    if (playback == nullptr) {
        return;
    }
    playback->inputs = M_INPUTS_STAGE;
    playback->slot = g_Session->run.stage;
    M_RestorePlayer(playback->file->stages[playback->slot].record);
    playback->frame = 0;
    playback->cursor = 0;
    playback->fps_cursor = 0;
}

void Replay_Step(void)
{
    if (m_Recording != nullptr) {
        M_Record(m_Recording);
    } else if (m_Playback != nullptr) {
        M_Play(m_Playback);
    }
}

bool Replay_HasPlayedStage(void)
{
    const M_PLAYBACK *const playback = m_Playback;
    return playback != nullptr && playback->inputs == M_INPUTS_STAGE
        && playback->cursor
        >= playback->file->stages[playback->slot].input_count;
}

// Writes the summary's name: its CP932 bytes, padded with spaces to eight.
static RESULT M_PutName(uint8_t *const summary, const char *const name)
{
    char *bytes = nullptr;
    MUST(Cp932_Encode(name, strlen(name), &bytes), "replay name");
    const size_t length = strlen(bytes);
    if (length > M_NAME_SIZE) {
        Mem_Free(bytes);
        return FAIL("replay name exceeds eight CP932 bytes");
    }
    memset(summary, ' ', M_NAME_SIZE);
    memcpy(summary, bytes, length);
    Mem_Free(bytes);
    return OK;
}

RESULT Replay_Save(WRITER *const writer, const REPLAY_SAVE_INFO *const info)
{
    M_RECORDING *const recording = m_Recording;
    if (recording == nullptr) {
        return OK;
    }
    uint8_t *const summary = recording->summary;
    MUST(M_PutName(summary, info->name));
    M_PutI32(summary, M_SUMMARY_DATE, (int32_t)info->date);
    M_PutI32(
        summary, M_SUMMARY_LAST_STAGE,
        info->cleared ? M_CLEARED_STAGE : g_Session->run.stage);
    WRITER body;
    Writer_OpenBuffer(&body, &g_HeapAllocator, "replay body");
    int32_t count = 0;
    for (int32_t i = 0; i < REPLAY_STAGE_SLOTS; i++) {
        count += recording->stages[i] != nullptr;
    }
    M_PutI32(summary, M_SUMMARY_STAGE_COUNT, count);
    M_PutI32(summary, M_SUMMARY_SCORE, g_Session->score.value);
    memcpy(summary + M_SUMMARY_SLOWDOWN, &info->slowdown, sizeof(float));
    Writer_WriteBytes(&body, summary, M_SUMMARY_SIZE);
    for (int32_t i = 0; i < REPLAY_STAGE_SLOTS; i++) {
        M_STAGE *const stage = recording->stages[i];
        if (stage == nullptr) {
            continue;
        }
        const size_t inputs_size =
            (size_t)stage->input_count * REPLAY_INPUT_SIZE;
        const int32_t input_count =
            M_I32At(stage->record, M_STAGE_INPUT_COUNT) + stage->input_count;
        M_PutI32(stage->record, M_STAGE_INPUT_COUNT, input_count);
        M_PutI32(
            stage->record, M_STAGE_DATA_SIZE,
            (int32_t)inputs_size + stage->fps_count);
        Writer_WriteBytes(&body, stage->record, REPLAY_STAGE_RECORD_SIZE);
        Writer_WriteBytes(&body, stage->inputs, inputs_size);
        Writer_WriteBytes(&body, stage->fps, (size_t)stage->fps_count);
    }
    REPLAY_FILE file = {};
    M_PutI32(file.header, M_HEADER_CAPACITY, M_INPUT_CAPACITY);
    file.body_size = Writer_Tell(&body);
    size_t capacity = 0;
    file.body = Writer_TakeBuffer(&body, &capacity);
    Result_Ignore(Writer_Close(&body));
    const RESULT result = Replay_Write(writer, &file);
    Allocator_Free(&g_HeapAllocator, file.body, capacity);
    return result;
}

void Replay_StopRecording(void)
{
    if (m_Recording != nullptr) {
        m_Recording->inputs = M_INPUTS_NONE;
    }
}

void Replay_Discard(void)
{
    if (m_Recording != nullptr) {
        Chain_Remove(&m_Recording->calc);
    }
    if (m_Playback != nullptr) {
        Chain_Remove(&m_Playback->calc);
    }
}
