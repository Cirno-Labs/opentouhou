#include "th095/replay.h"

#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/session.h"
#include "th095/settings.h"

#include "core/base/color.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "stg/chain.h"
#include "stg/crypt.h"
#include "stg/lzss.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define M_MAGIC 0x72353974 // "t95r"
#define M_VERSION 1
#define M_GAME_VERSION 0x102
#define M_HEADER_SIZE 0x24
#define M_HEADER_USER_OFFSET 0xc
#define M_HEADER_GAME_VERSION 0x10
#define M_HEADER_PACKED_SIZE 0x1c
#define M_HEADER_SIZE_AT 0x20

#define M_USER_MAGIC 0x52455355 // "USER"
#define M_USER_HEADER_SIZE 0xc
#define M_USER_INFO 0
#define M_USER_COMMENT 1

#define M_RECORD_SCORE_INDEX 0x0
#define M_RECORD_LEVEL 0x2
#define M_RECORD_SCENE 0x3
#define M_RECORD_RNG_SEED 0x4
#define M_RECORD_NAME 0x7
#define M_RECORD_NAME_BYTES 9
#define M_RECORD_DATE 0x10
#define M_RECORD_SCORE 0x14
#define M_RECORD_CONFIG 0x18
#define M_RECORD_SLOWDOWN 0xe0
#define M_RECORD_INPUTS_SIZE 0xf0
#define M_RECORD_FPS_SIZE 0xf4

#define M_CONFIG_BINDINGS 0x0
#define M_CONFIG_VERSION 0xa4
#define M_CONFIG_PAD_X 0xa8
#define M_CONFIG_PAD_Y 0xaa
#define M_CONFIG_COLOR 0xac
#define M_CONFIG_MUSIC 0xad
#define M_CONFIG_SOUND 0xae
#define M_CONFIG_WINDOWED 0xaf
#define M_CONFIG_EFFECTS 0xb1
#define M_CONFIG_DEVICES 0xb2
#define M_CONFIG_BGM_VOLUME 0xb5
#define M_CONFIG_SE_VOLUME 0xb6

#define M_LEVEL_EXTRA 10
#define M_SCENE_STRIDE 10 // between the score records of two levels

#define M_CALC_PRIORITY 7
#define M_DRAW_PRIORITY 3
#define M_FPS_FRAMES 30
#define M_RECORD_FPS 60
#define M_FPS_LOW 30
#define M_FPS_FAIR 50

// The key bindings of a new configuration, which the record keeps: for
// each of the two players, a joystick's buttons, then virtual keys, then
// DirectInput scan codes, each for aim, photo, focus, menu, up, down, left,
// right and skip.
static const int16_t m_DefaultBindings[6][9] = {
    { 1, 0, 9, 2, -1, -1, -1, -1, 1 },
    { 90, 88, 16, 27, 38, 40, 37, 39, 17 },
    { 44, 45, 42, 1, 200, 208, 203, 205, 29 },
    { 1, 0, 9, 2, -1, -1, -1, -1, 1 },
    { 90, 88, 16, 27, 38, 40, 37, 39, 17 },
    { 44, 45, 42, 1, 200, 208, 203, 205, 29 },
};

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

static void M_PutI32(uint8_t *const data, const size_t at, const int32_t value)
{
    memcpy(data + at, &value, sizeof(value));
}

static void M_PutU16(uint8_t *const data, const size_t at, const uint16_t value)
{
    memcpy(data + at, &value, sizeof(value));
}

static void M_ReadRecord(REPLAY_FILE *const file)
{
    const uint8_t *const body = file->body;
    const char *const bytes = (const char *)body + M_RECORD_NAME;
    const char *const end = memchr(bytes, 0, M_RECORD_NAME_BYTES);
    const size_t length =
        end != nullptr ? (size_t)(end - bytes) : M_RECORD_NAME_BYTES;
    char *name = nullptr;
    if (Result_Ignore(Cp932_DecodeText(bytes, length, &name))) {
        snprintf(file->name, sizeof(file->name), "%s", name);
        Mem_Free(name);
    }
    file->level = (int8_t)body[M_RECORD_LEVEL];
    file->scene = (int8_t)body[M_RECORD_SCENE];
    memcpy(&file->rng_seed, body + M_RECORD_RNG_SEED, sizeof(uint16_t));
    file->date = (uint32_t)M_I32At(body, M_RECORD_DATE);
    file->score = M_I32At(body, M_RECORD_SCORE);
    memcpy(&file->slowdown, body + M_RECORD_SLOWDOWN, sizeof(float));
}

static RESULT M_ReadStreams(REPLAY_FILE *const file)
{
    const uint8_t *const body = file->body;
    const uint32_t inputs_size = (uint32_t)M_I32At(body, M_RECORD_INPUTS_SIZE);
    const uint32_t fps_size = (uint32_t)M_I32At(body, M_RECORD_FPS_SIZE);
    const size_t room = file->body_size - REPLAY_RECORD_SIZE;
    FAIL_IF(
        inputs_size > room || fps_size > room - inputs_size,
        "replay inputs reach past the data");
    file->inputs = body + REPLAY_RECORD_SIZE;
    file->input_count = (int32_t)(inputs_size / REPLAY_INPUT_SIZE);
    file->fps = file->inputs + inputs_size;
    file->fps_count = (int32_t)fps_size;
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
    uint8_t header[M_HEADER_SIZE] = {};
    Reader_ReadBytes(reader, header, sizeof(header));
    MUST(Reader_Result(reader));
    uint16_t version = 0;
    memcpy(&version, header + sizeof(uint32_t), sizeof(version));
    const uint32_t packed_size =
        (uint32_t)M_I32At(header, M_HEADER_PACKED_SIZE);
    const uint32_t size = (uint32_t)M_I32At(header, M_HEADER_SIZE_AT);
    FAIL_IF(M_I32At(header, 0) != M_MAGIC, "replay has no t95r magic");
    FAIL_IF(version != M_VERSION, "unsupported replay version %d", version);
    FAIL_IF(
        packed_size > Reader_Remaining(reader) || packed_size > INT32_MAX
            || size < REPLAY_RECORD_SIZE
            || size / LZSS_MAX_UNPACKED_PER_PACKED > packed_size,
        "replay sizes reach past its data");
    file->body_size = size;
    file->body = Allocator_AllocZ(&g_HeapAllocator, size);
    MUST(M_Unpack(reader, packed_size, file));
    M_ReadRecord(file);
    return M_ReadStreams(file);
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

static void M_PrintInfo(WRITER *const text, const REPLAY_FILE *const file)
{
    const uint8_t *const body = file->body;
    char name[M_RECORD_NAME_BYTES + 1] = {};
    memcpy(name, body + M_RECORD_NAME, M_RECORD_NAME_BYTES);
    const int8_t level = (int8_t)body[M_RECORD_LEVEL];
    const int8_t scene = (int8_t)body[M_RECORD_SCENE];
    const time_t date = (uint32_t)M_I32At(body, M_RECORD_DATE);
    const struct tm *const local = localtime(&date);
    float slowdown = 0.0f;
    memcpy(&slowdown, body + M_RECORD_SLOWDOWN, sizeof(slowdown));
    char level_line[16];
    if (level == M_LEVEL_EXTRA) {
        snprintf(level_line, sizeof(level_line), "Level EX\r\n");
    } else {
        snprintf(level_line, sizeof(level_line), "Level %d\r\n", level + 1);
    }
    // The name stays in CP932 bytes; the heading is CP932 too.
    char line[256];
    snprintf(
        line, sizeof(line),
        "\x93\x8c\x95\xfb\x95\xb6\x89\xd4\x92\x9f \x83\x8a\x83\x76\x83\x8c"
        "\x83\x43\x83\x74\x83\x40\x83\x43\x83\x8b\x8f\xee\x95\xf1\r\n"
        "Version 1.02a\r\n"
        "Name %s\r\n"
        "%s"
        "Scene %d\r\n"
        "Date %.2d/%.2d/%.2d %.2d:%.2d\r\n"
        "Score %d\r\n"
        "Slow Rate %2.2f\r\n",
        name, level_line, scene + 1,
        local != nullptr ? local->tm_year % 100 : 0,
        local != nullptr ? local->tm_mon + 1 : 0,
        local != nullptr ? local->tm_mday : 0,
        local != nullptr ? local->tm_hour : 0,
        local != nullptr ? local->tm_min : 0, M_I32At(body, M_RECORD_SCORE),
        (double)slowdown);
    Writer_WriteBytes(text, line, strlen(line));
}

void Replay_Summarize(const REPLAY_FILE *const file, REPLAY_SUMMARY *const out)
{
    memset(out, 0, sizeof(*out));
    memcpy(out->name, file->name, sizeof(out->name));
    out->date = file->date;
    out->score = file->score;
    out->slowdown = file->slowdown;
    out->level = file->level;
    out->scene = file->scene;
}

static void M_WriteUser(
    WRITER *const writer, const uint8_t kind, const char *const text,
    const size_t length)
{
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
}

static void M_WriteUsers(WRITER *const writer, const REPLAY_FILE *const file)
{
    WRITER text;
    Writer_OpenBuffer(&text, &g_HeapAllocator, "replay info");
    M_PrintInfo(&text, file);
    size_t size = 0;
    const size_t length = Writer_Tell(&text);
    char *const info = (char *)Writer_TakeBuffer(&text, &size);
    Result_Ignore(Writer_Close(&text));
    M_WriteUser(writer, M_USER_INFO, info, length);
    Allocator_Free(&g_HeapAllocator, info, size);
    // "コメントを書けます", in CP932.
    const char *const comment =
        "\x83\x52\x83\x81\x83\x93\x83\x67\x82\xf0\x8f\x91\x82\xaf\x82\xdc"
        "\x82\xb7";
    M_WriteUser(writer, M_USER_COMMENT, comment, strlen(comment));
}

RESULT Replay_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    FAIL_IF(
        file->body_size < REPLAY_RECORD_SIZE || file->body_size > INT32_MAX,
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
    uint8_t header[M_HEADER_SIZE] = {};
    M_PutI32(header, 0, M_MAGIC);
    M_PutU16(header, sizeof(uint32_t), M_VERSION);
    const int32_t user_offset = (int32_t)(packed_size + M_HEADER_SIZE);
    M_PutI32(header, M_HEADER_USER_OFFSET, user_offset);
    M_PutI32(header, M_HEADER_GAME_VERSION, M_GAME_VERSION);
    M_PutI32(header, M_HEADER_PACKED_SIZE, (int32_t)packed_size);
    M_PutI32(header, M_HEADER_SIZE_AT, (int32_t)file->body_size);
    Writer_WriteBytes(writer, header, sizeof(header));
    Writer_WriteBytes(writer, data, packed_size);
    Allocator_Free(&g_HeapAllocator, packed, capacity);
    Allocator_Free(&g_HeapAllocator, sealed, capacity);
    M_WriteUsers(writer, file);
    return Writer_Result(writer);
}

typedef struct {
    uint8_t record[REPLAY_RECORD_SIZE];
    uint8_t *inputs;
    int32_t input_count;
    int32_t input_capacity;
    uint8_t *fps;
    int32_t fps_count;
    int32_t fps_capacity;
} M_RECORDING;

typedef struct {
    REPLAY_FILE *file;
    int32_t cursor; // the next input record
    int32_t fps_cursor; // the next frame rate sample
    uint8_t fps; // the recorded frame rate shown
} M_PLAYBACK;

typedef struct {
    M_RECORDING *recording;
    M_PLAYBACK *playback;
    int32_t frame; // the calcs since the inputs started
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
} M_REPLAY;

static M_REPLAY m_Replay;
static char *m_SelectedPath;

static const VEC3 m_FpsPos = { 485.0f, 452.0f, 0.0f };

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

static void M_PutConfig(uint8_t *const config)
{
    const SETTINGS *const settings = g_Settings;
    memcpy(
        config + M_CONFIG_BINDINGS, m_DefaultBindings,
        sizeof(m_DefaultBindings));
    M_PutI32(config, M_CONFIG_VERSION, 0x95001);
    M_PutU16(config, M_CONFIG_PAD_X, 600);
    M_PutU16(config, M_CONFIG_PAD_Y, 600);
    config[M_CONFIG_COLOR] = (uint8_t)settings->color;
    config[M_CONFIG_MUSIC] = (uint8_t)settings->music;
    config[M_CONFIG_SOUND] = settings->sound ? 1 : 0;
    config[M_CONFIG_WINDOWED] = 1;
    config[M_CONFIG_EFFECTS] = 2;
    // The first two players' devices, and none for the third.
    config[M_CONFIG_DEVICES] = 0;
    config[M_CONFIG_DEVICES + 1] = 1;
    config[M_CONFIG_DEVICES + 2] = 2;
    config[M_CONFIG_BGM_VOLUME] = (uint8_t)settings->bgm_volume;
    config[M_CONFIG_SE_VOLUME] = (uint8_t)settings->se_volume;
}

static void M_Record(M_RECORDING *const recording, const int32_t frame)
{
    Buttons_TakeLive();
    if (frame % M_FPS_FRAMES == 0) {
        recording->fps = M_Grow(
            recording->fps, &recording->fps_capacity, recording->fps_count + 1,
            1);
        recording->fps[recording->fps_count++] = M_RECORD_FPS;
    }
    recording->inputs = M_Grow(
        recording->inputs, &recording->input_capacity,
        recording->input_count + 1, REPLAY_INPUT_SIZE);
    const uint16_t input[] = {
        g_PlayButtons->word,
        g_PlayButtons->pressed,
        g_PlayButtons->released,
    };
    uint8_t *const at =
        recording->inputs + (size_t)recording->input_count * REPLAY_INPUT_SIZE;
    memcpy(at, input, REPLAY_INPUT_SIZE);
    recording->input_count++;
}

static void M_Play(M_PLAYBACK *const playback, const int32_t frame)
{
    const REPLAY_FILE *const file = playback->file;
    // The original reads on past the inputs; the port plays no buttons
    // there.
    uint16_t input[3] = {};
    if (playback->cursor < file->input_count) {
        const size_t at = (size_t)playback->cursor * REPLAY_INPUT_SIZE;
        memcpy(input, file->inputs + at, REPLAY_INPUT_SIZE);
    }
    Buttons_Play(input[0], input[1], input[2]);
    playback->cursor++;
    if (frame % M_FPS_FRAMES == 0) {
        playback->fps = playback->fps_cursor < file->fps_count
            ? file->fps[playback->fps_cursor]
            : 0;
        playback->fps_cursor++;
    }
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    M_REPLAY *const replay = arg;
    if (replay->recording != nullptr) {
        M_Record(replay->recording, replay->frame);
    } else if (replay->playback != nullptr) {
        M_Play(replay->playback, replay->frame);
    }
    replay->frame++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawFps(void *const arg)
{
    const M_REPLAY *const replay = arg;
    if (replay->playback == nullptr) {
        return CHAIN_CONTINUE;
    }
    const uint8_t fps = replay->playback->fps;
    if (fps < M_FPS_LOW) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0x50, 0x50, 0xff));
    } else if (fps < M_FPS_FAIR) {
        Ascii_SetColor(COLOR_ARGB(0xff, 0xa0, 0xa0, 0xff));
    }
    Ascii_AddFormat(m_FpsPos, "%3d", fps);
    Ascii_SetColor(COLOR_WHITE);
    return CHAIN_CONTINUE;
}

void Replay_Select(const char *const path)
{
    Mem_Free(m_SelectedPath);
    m_SelectedPath = path != nullptr ? Str_Dup(path) : nullptr;
}

static void M_StartRecording(void)
{
    M_RECORDING *const recording = Mem_AllocZ(sizeof(M_RECORDING));
    uint8_t *const record = recording->record;
    const int32_t level = g_Session->level;
    const int32_t scene = g_Session->scene;
    const int32_t index = level * M_SCENE_STRIDE + scene;
    M_PutU16(record, M_RECORD_SCORE_INDEX, (uint16_t)index);
    record[M_RECORD_LEVEL] = (uint8_t)level;
    record[M_RECORD_SCENE] = (uint8_t)scene;
    M_PutU16(record, M_RECORD_RNG_SEED, g_Random->seed);
    M_PutConfig(record + M_RECORD_CONFIG);
    m_Replay.recording = recording;
}

static RESULT M_StartPlayback(const char *const path)
{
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
    m_Replay.playback = playback;
    Session_SetScene(file->level, file->scene);
    Random_Seed(file->rng_seed);
    return OK;
}

RESULT Replay_Register(void)
{
    Replay_Discard();
    Buttons_ClearPlay();
    if (m_SelectedPath != nullptr) {
        return M_StartPlayback(m_SelectedPath);
    }
    M_StartRecording();
    return OK;
}

RESULT Replay_StartInputs(void)
{
    if (m_Replay.recording == nullptr && m_Replay.playback == nullptr) {
        return OK;
    }
    m_Replay.frame = 0;
    Chain_InitElem(&m_Replay.calc, M_Calc, &m_Replay);
    Chain_InitElem(&m_Replay.draw, M_DrawFps, &m_Replay);
    MUST(Chain_AddCalc(&m_Replay.calc, M_CALC_PRIORITY));
    return Chain_AddDraw(&m_Replay.draw, M_DRAW_PRIORITY);
}

bool Replay_IsPlaying(void)
{
    return m_Replay.playback != nullptr;
}

static RESULT M_PutName(uint8_t *const record, const char *const name)
{
    char *bytes = nullptr;
    MUST(Cp932_Encode(name, strlen(name), &bytes), "replay name");
    const size_t length = strlen(bytes);
    if (length > REPLAY_NAME_SIZE) {
        Mem_Free(bytes);
        return FAIL("replay name exceeds eight CP932 bytes");
    }
    memset(record + M_RECORD_NAME, ' ', REPLAY_NAME_SIZE);
    memcpy(record + M_RECORD_NAME, bytes, length);
    record[M_RECORD_NAME + REPLAY_NAME_SIZE] = 0;
    Mem_Free(bytes);
    return OK;
}

RESULT Replay_Save(WRITER *const writer, const REPLAY_SAVE_INFO *const info)
{
    const M_RECORDING *const recording = m_Replay.recording;
    if (recording == nullptr) {
        return OK;
    }
    uint8_t record[REPLAY_RECORD_SIZE];
    memcpy(record, recording->record, sizeof(record));
    MUST(M_PutName(record, info->name));
    M_PutI32(record, M_RECORD_DATE, (int32_t)info->date);
    M_PutI32(record, M_RECORD_SCORE, g_Session->score);
    memcpy(record + M_RECORD_SLOWDOWN, &info->slowdown, sizeof(float));
    const size_t inputs_size =
        (size_t)recording->input_count * REPLAY_INPUT_SIZE;
    M_PutI32(record, M_RECORD_INPUTS_SIZE, (int32_t)inputs_size);
    M_PutI32(record, M_RECORD_FPS_SIZE, recording->fps_count);
    WRITER body;
    Writer_OpenBuffer(&body, &g_HeapAllocator, "replay body");
    Writer_WriteBytes(&body, record, sizeof(record));
    Writer_WriteBytes(&body, recording->inputs, inputs_size);
    Writer_WriteBytes(&body, recording->fps, (size_t)recording->fps_count);
    REPLAY_FILE file = {};
    file.body_size = Writer_Tell(&body);
    size_t capacity = 0;
    file.body = Writer_TakeBuffer(&body, &capacity);
    Result_Ignore(Writer_Close(&body));
    const RESULT result = Replay_Write(writer, &file);
    Allocator_Free(&g_HeapAllocator, file.body, capacity);
    return result;
}

void Replay_Discard(void)
{
    Chain_Remove(&m_Replay.calc);
    Chain_Remove(&m_Replay.draw);
    M_RECORDING *const recording = m_Replay.recording;
    if (recording != nullptr) {
        Mem_Free(recording->inputs);
        Mem_Free(recording->fps);
        Mem_Free(recording);
    }
    M_PLAYBACK *const playback = m_Replay.playback;
    if (playback != nullptr) {
        Replay_Free(playback->file);
        Mem_Free(playback);
    }
    memset(&m_Replay, 0, sizeof(m_Replay));
}
