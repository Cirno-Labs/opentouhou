#include "th08/replay.h"

#include "th08/buttons.h"
#include "th08/gui.h"
#include "th08/progress.h"
#include "th08/session.h"
#include "th08/settings.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/math/x87.h"
#include "stg/chain.h"
#include "stg/lzss.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define M_PLAIN_SIZE 0x68
#define M_FILL_OFFSET 0x14
#define M_KEY_OFFSET 0x15
#define M_CIPHER_START 0x18
#define M_HEADER_SIZE 0x134
#define M_STAGE_HEADER_SIZE 0x24
#define M_FRAME_SIZE 2
#define M_VERSION 6
#define M_CHECKSUM_START 0x3f000318u
#define M_CONFIG_SCORE_DISABLED 0x25
#define M_NAME_SIZE 9
#define M_SLOTS 9
// SaveReplay packs the data from a buffer of 4 MiB.
#define M_MAX_DATA_SIZE 0x400000

#define M_PLAY_PRIORITY 6
#define M_START_PRIORITY 7
#define M_RECORD_PRIORITY 17
#define M_RESTART_PRIORITY 18
#define M_FPS_FRAMES 30
// The port runs at the rate the original aims for and keeps no clock
// streak, so recording stores 60 without the fast clock bit.
#define M_RECORD_FPS 60
#define M_FRAMES_AFTER_CLEAR 3
#define M_CONFIG_LIVES 0x1c
#define M_CONFIG_SIZE 0x3c
#define M_VERSION_BYTE 100
#define M_SUB_VERSION 0x100
#define M_FORMAT_VERSION 30
#define M_TEAM_COUNT 4

typedef struct {
    uint32_t size; // the file up to the user section
    uint32_t compressed_size;
    uint32_t data_size;
    uint32_t image_size; // the plain header and the data
    uint32_t stages[M_SLOTS];
    uint32_t fps[M_SLOTS];
} M_LAYOUT;

static uint32_t M_U32(const uint8_t *const bytes, const size_t offset)
{
    return (uint32_t)bytes[offset] | (uint32_t)bytes[offset + 1] << 8
        | (uint32_t)bytes[offset + 2] << 16 | (uint32_t)bytes[offset + 3] << 24;
}

static RESULT M_Decrypt(uint8_t *const bytes, const size_t size)
{
    FAIL_IF(memcmp(bytes, "T8RP", 4) != 0, "invalid replay magic");
    const uint16_t version = (uint16_t)(bytes[4] | bytes[5] << 8);
    FAIL_IF(version != M_VERSION, "unsupported replay version 0x%x", version);
    FAIL_IF(bytes[6] != 0, "replays with seeds are not supported");
    const uint32_t body_size = M_U32(bytes, 0xc);
    FAIL_IF(
        body_size < M_PLAIN_SIZE || body_size > size,
        "replay size does not match the file");
    uint8_t key = bytes[M_KEY_OFFSET];
    for (size_t i = M_CIPHER_START; i < body_size; i++) {
        bytes[i] = (uint8_t)(bytes[i] - key);
        key = (uint8_t)(key + 7);
    }
    uint32_t checksum = M_CHECKSUM_START;
    for (size_t i = M_KEY_OFFSET; i < body_size; i++) {
        checksum += bytes[i];
    }
    FAIL_IF(checksum != M_U32(bytes, 0x10), "replay checksum does not match");
    return OK;
}

static RESULT M_ReadLayout(const uint8_t *const bytes, M_LAYOUT *const out)
{
    out->size = M_U32(bytes, 0xc);
    out->compressed_size = M_U32(bytes, 0x18);
    out->data_size = M_U32(bytes, 0x1c);
    for (int32_t i = 0; i < M_SLOTS; i++) {
        out->stages[i] = M_U32(bytes, 0x20 + (size_t)i * 4);
        out->fps[i] = M_U32(bytes, 0x44 + (size_t)i * 4);
    }
    FAIL_IF(
        out->compressed_size != out->size - M_PLAIN_SIZE,
        "replay compressed size does not match the file");
    FAIL_IF(
        out->data_size < M_HEADER_SIZE - M_PLAIN_SIZE
            || out->data_size > M_MAX_DATA_SIZE,
        "replay data size is invalid");
    out->image_size = out->data_size + M_PLAIN_SIZE;
    return OK;
}

static RESULT M_Decompress(
    const uint8_t *const bytes, const M_LAYOUT *const layout,
    uint8_t *const out)
{
    memcpy(out, bytes, M_PLAIN_SIZE);
    READER packed;
    Reader_OpenBuffer(
        &packed, bytes + M_PLAIN_SIZE, layout->compressed_size, nullptr);
    size_t decoded = 0;
    const RESULT result = Lzss_Decode(
        &packed, out + M_PLAIN_SIZE, layout->data_size, &decoded, nullptr);
    Reader_Close(&packed);
    MUST(result, "replay data");
    FAIL_IF(decoded != layout->data_size, "replay data is truncated");
    return OK;
}

// Returns where the region at offset ends: at the next stage or frame rate
// region, or at the end of the data. SaveReplay writes every stage, then
// every frame rate region, so the last stage ends at the first frame rates.
static size_t M_RegionEnd(const M_LAYOUT *const layout, const uint32_t offset)
{
    size_t end = layout->image_size;
    for (int32_t i = 0; i < M_SLOTS; i++) {
        if (layout->stages[i] > offset && layout->stages[i] < end) {
            end = layout->stages[i];
        }
        if (layout->fps[i] > offset && layout->fps[i] < end) {
            end = layout->fps[i];
        }
    }
    return end;
}

static RESULT M_ReadStage(READER *const reader, REPLAY_STAGE *const stage)
{
    FAIL_IF(
        Reader_Remaining(reader) < M_STAGE_HEADER_SIZE + M_FRAME_SIZE,
        "replay stage is too short");
    FAIL_IF(
        (Reader_Remaining(reader) - M_STAGE_HEADER_SIZE) % M_FRAME_SIZE != 0,
        "replay stage has a partial frame");
    stage->score = Reader_ReadI32(reader);
    stage->point_items_total = Reader_ReadI32(reader);
    stage->graze_total = Reader_ReadI32(reader);
    stage->point_extends = Reader_ReadI32(reader);
    stage->next_extend_points = Reader_ReadI32(reader);
    stage->max_point_value = Reader_ReadI32(reader);
    stage->gauge = (int16_t)Reader_ReadU16(reader);
    stage->rng_seed = Reader_ReadU16(reader);
    stage->power = Reader_ReadU8(reader);
    stage->lives = Reader_ReadU8(reader);
    stage->bombs = Reader_ReadU8(reader);
    stage->rank = Reader_ReadU8(reader);
    stage->power_item_combo = Reader_ReadU8(reader);
    stage->spell_cards = Reader_ReadU8(reader);
    stage->clock = (int8_t)Reader_ReadU8(reader);
    stage->unknown = Reader_ReadU8(reader);
    stage->frame_count = (int32_t)(Reader_Remaining(reader) / M_FRAME_SIZE);
    stage->frames =
        Mem_AllocArr((size_t)stage->frame_count, sizeof(REPLAY_FRAME));
    for (int32_t i = 0; i < stage->frame_count; i++) {
        stage->frames[i].buttons = Reader_ReadU16(reader);
    }
    return Reader_Result(reader);
}

static RESULT M_ReadSlot(
    READER *const reader, const M_LAYOUT *const layout, const int32_t slot,
    REPLAY_FILE *const file)
{
    const uint32_t stage = layout->stages[slot];
    const uint32_t fps = layout->fps[slot];
    FAIL_IF(
        stage < M_HEADER_SIZE || stage >= layout->image_size
            || fps < M_HEADER_SIZE || fps >= layout->image_size,
        "replay slot %d is outside the data", slot);
    Reader_Seek(reader, stage);
    READER stage_reader =
        Reader_Slice(reader, M_RegionEnd(layout, stage) - stage);
    file->stages[slot] = Mem_AllocZ(sizeof(REPLAY_STAGE));
    MUST(
        M_ReadStage(&stage_reader, file->stages[slot]), "replay slot %d", slot);
    const size_t fps_count = M_RegionEnd(layout, fps) - fps;
    Reader_Seek(reader, fps);
    file->fps[slot] = Reader_ReadAlloc(reader, fps_count, &g_HeapAllocator);
    file->fps_counts[slot] = (int32_t)fps_count;
    return Reader_Result(reader);
}

static RESULT M_ReadName(READER *const reader, REPLAY_FILE *const file)
{
    char name_bytes[M_NAME_SIZE];
    Reader_ReadBytes(reader, name_bytes, sizeof(name_bytes));
    size_t name_size = 0;
    while (name_size < sizeof(name_bytes) && name_bytes[name_size] != '\0') {
        name_size++;
    }
    FAIL_IF(name_size == sizeof(name_bytes), "replay name is not terminated");
    char *name = nullptr;
    MUST(Cp932_Decode(name_bytes, name_size, &name), "replay name");
    const size_t size = strlen(name);
    if (size >= sizeof(file->name)) {
        Mem_Free(name);
        return FAIL("replay name is too long");
    }
    memcpy(file->name, name, size + 1);
    Mem_Free(name);
    return OK;
}

static RESULT M_Read(
    READER *const reader, const M_LAYOUT *const layout, REPLAY_FILE *const file)
{
    Reader_Seek(reader, 7);
    file->saved = Reader_ReadU8(reader);
    Reader_ReadBytes(
        reader, file->unknown.after_flags, sizeof(file->unknown.after_flags));
    Reader_Seek(reader, M_FILL_OFFSET);
    file->random[2] = Reader_ReadU8(reader);
    file->random[0] = Reader_ReadU8(reader);
    Reader_ReadBytes(
        reader, file->unknown.after_key, sizeof(file->unknown.after_key));
    Reader_Seek(reader, M_PLAIN_SIZE);
    file->random[1] = Reader_ReadU8(reader);
    file->version_byte = Reader_ReadU8(reader);
    file->shot = Reader_ReadU8(reader);
    file->difficulty = Reader_ReadU8(reader);
    FAIL_IF(
        file->shot >= SHOT_TYPE_COUNT, "invalid replay shot %u", file->shot);
    FAIL_IF(
        file->difficulty >= DIFFICULTY_COUNT, "invalid replay difficulty %u",
        file->difficulty);
    Reader_ReadBytes(reader, file->date, sizeof(file->date));
    file->date[sizeof(file->date) - 1] = '\0';
    for (size_t i = 0; file->date[i] != '\0'; i++) {
        FAIL_IF((uint8_t)file->date[i] > 0x7f, "replay date is not ASCII");
    }
    MUST(M_ReadName(reader, file));
    file->in_practice = Reader_ReadU8(reader) != 0;
    file->spell_card = (int16_t)Reader_ReadU16(reader);
    Reader_ReadBytes(
        reader, file->spell_card_name, sizeof(file->spell_card_name));
    file->sub_version = Reader_ReadU16(reader);
    file->score = Reader_ReadU32(reader);
    Reader_ReadBytes(reader, file->config, sizeof(file->config));
    FAIL_IF(
        file->config[M_CONFIG_SCORE_DISABLED] != 0,
        "replay was recorded with scores disabled");
    Reader_ReadBytes(
        reader, file->unknown.after_config, sizeof(file->unknown.after_config));
    file->slowdown_plus = Reader_ReadF32(reader);
    file->slowdown = Reader_ReadF32(reader);
    file->clear_level = Reader_ReadU8(reader);
    Reader_ReadBytes(
        reader, file->unknown.after_clear_level,
        sizeof(file->unknown.after_clear_level));
    file->format_version = Reader_ReadU32(reader);
    file->exe_size = Reader_ReadU32(reader);
    file->exe_checksum = Reader_ReadU32(reader);
    Reader_ReadBytes(reader, file->exe_version, sizeof(file->exe_version));
    file->exe_version[sizeof(file->exe_version) - 1] = '\0';
    Reader_ReadBytes(
        reader, file->unknown.after_exe_version,
        sizeof(file->unknown.after_exe_version));
    MUST(Reader_Result(reader));
    bool any_stage = false;
    for (int32_t slot = 0; slot < M_SLOTS; slot++) {
        if (layout->stages[slot] != 0 || layout->fps[slot] != 0) {
            any_stage = true;
            MUST(M_ReadSlot(reader, layout, slot, file));
        }
    }
    FAIL_IF(!any_stage, "replay has no stages");
    return OK;
}

static RESULT M_Decode(
    uint8_t *const bytes, const size_t size, const char *const name,
    REPLAY_FILE *const file)
{
    MUST(M_Decrypt(bytes, size));
    M_LAYOUT layout = {};
    MUST(M_ReadLayout(bytes, &layout));
    uint8_t *const data = Mem_Alloc(layout.image_size);
    RESULT result = M_Decompress(bytes, &layout, data);
    if (IS_OK(result)) {
        READER reader;
        Reader_OpenBuffer(&reader, data, layout.image_size, name);
        result = M_Read(&reader, &layout, file);
        Reader_Close(&reader);
    }
    Mem_Free(data);
    MUST(result);
    file->user_size = (int32_t)(size - layout.size);
    if (file->user_size > 0) {
        file->user = Mem_Alloc((size_t)file->user_size);
        memcpy(file->user, bytes + layout.size, (size_t)file->user_size);
    }
    return OK;
}

static void M_WriteStage(WRITER *const writer, const REPLAY_STAGE *const stage)
{
    Writer_WriteI32(writer, stage->score);
    Writer_WriteI32(writer, stage->point_items_total);
    Writer_WriteI32(writer, stage->graze_total);
    Writer_WriteI32(writer, stage->point_extends);
    Writer_WriteI32(writer, stage->next_extend_points);
    Writer_WriteI32(writer, stage->max_point_value);
    Writer_WriteU16(writer, (uint16_t)stage->gauge);
    Writer_WriteU16(writer, stage->rng_seed);
    Writer_WriteU8(writer, stage->power);
    Writer_WriteU8(writer, stage->lives);
    Writer_WriteU8(writer, stage->bombs);
    Writer_WriteU8(writer, stage->rank);
    Writer_WriteU8(writer, stage->power_item_combo);
    Writer_WriteU8(writer, stage->spell_cards);
    Writer_WriteU8(writer, (uint8_t)stage->clock);
    Writer_WriteU8(writer, stage->unknown);
    for (int32_t i = 0; i < stage->frame_count; i++) {
        Writer_WriteU16(writer, stage->frames[i].buttons);
    }
}

// Encodes the name as SaveReplay stores it: over the first four bytes of
// "NO NAME", which stay past a shorter name's terminator.
static RESULT M_EncodeName(
    const REPLAY_FILE *const file, uint8_t out[M_NAME_SIZE])
{
    char *name = nullptr;
    MUST(Cp932_Encode(file->name, strlen(file->name), &name), "replay name");
    const size_t name_size = strlen(name);
    if (name_size >= M_NAME_SIZE) {
        Mem_Free(name);
        return FAIL("replay name exceeds eight CP932 bytes");
    }
    memset(out, 0, M_NAME_SIZE);
    memcpy(out, "NO N", 4);
    memcpy(out, name, name_size + 1);
    Mem_Free(name);
    return OK;
}

// Writes the header and every present slot's stage and frame rates, as
// SaveReplay lays out the data before it is compressed. Leaves the
// checksum and compressedSize fields zero, for M_Encode to fill once the
// data is compressed.
static RESULT M_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    const uint8_t *const random = file->random;
    uint32_t stage_offsets[M_SLOTS] = {};
    uint32_t fps_offsets[M_SLOTS] = {};
    size_t offset = M_HEADER_SIZE;
    for (int32_t slot = 0; slot < M_SLOTS; slot++) {
        if (file->stages[slot] == nullptr) {
            continue;
        }
        FAIL_IF(
            file->stages[slot]->frame_count < 0
                || file->stages[slot]->frame_count
                    > (INT32_MAX - M_STAGE_HEADER_SIZE) / M_FRAME_SIZE,
            "replay frame count exceeds its size range");
        const size_t stage_size = M_STAGE_HEADER_SIZE
            + (size_t)file->stages[slot]->frame_count * M_FRAME_SIZE;
        FAIL_IF(
            offset > UINT32_MAX || stage_size > UINT32_MAX - offset,
            "replay exceeds its offset range");
        stage_offsets[slot] = (uint32_t)offset;
        offset += stage_size;
    }
    for (int32_t slot = 0; slot < M_SLOTS; slot++) {
        if (file->stages[slot] == nullptr) {
            continue;
        }
        FAIL_IF(
            offset > UINT32_MAX
                || (size_t)file->fps_counts[slot] > UINT32_MAX - offset,
            "replay exceeds its offset range");
        fps_offsets[slot] = (uint32_t)offset;
        offset += (size_t)file->fps_counts[slot];
    }
    FAIL_IF(
        offset - M_PLAIN_SIZE > M_MAX_DATA_SIZE,
        "replay data exceeds its size range");
    uint8_t name[M_NAME_SIZE];
    MUST(M_EncodeName(file, name));

    Writer_WriteBytes(writer, "T8RP", 4);
    Writer_WriteU16(writer, M_VERSION);
    Writer_WriteU8(writer, 0);
    Writer_WriteU8(writer, file->saved);
    Writer_WriteBytes(
        writer, file->unknown.after_flags, sizeof(file->unknown.after_flags));
    Writer_WriteU32(writer, 0);
    Writer_WriteU32(writer, 0);
    Writer_WriteU8(writer, random[2]);
    Writer_WriteU8(writer, random[0]);
    Writer_WriteBytes(
        writer, file->unknown.after_key, sizeof(file->unknown.after_key));
    Writer_WriteU32(writer, 0);
    Writer_WriteU32(writer, (uint32_t)(offset - M_PLAIN_SIZE));
    for (int32_t i = 0; i < M_SLOTS; i++) {
        Writer_WriteU32(writer, stage_offsets[i]);
    }
    for (int32_t i = 0; i < M_SLOTS; i++) {
        Writer_WriteU32(writer, fps_offsets[i]);
    }
    Writer_WriteU8(writer, random[1]);
    Writer_WriteU8(writer, file->version_byte);
    Writer_WriteU8(writer, file->shot);
    Writer_WriteU8(writer, file->difficulty);
    Writer_WriteBytes(writer, file->date, sizeof(file->date));
    Writer_WriteBytes(writer, name, sizeof(name));
    Writer_WriteU8(writer, file->in_practice ? 1 : 0);
    Writer_WriteU16(writer, (uint16_t)file->spell_card);
    Writer_WriteBytes(
        writer, file->spell_card_name, sizeof(file->spell_card_name));
    Writer_WriteU16(writer, file->sub_version);
    Writer_WriteU32(writer, file->score);
    Writer_WriteBytes(writer, file->config, sizeof(file->config));
    Writer_WriteBytes(
        writer, file->unknown.after_config, sizeof(file->unknown.after_config));
    Writer_WriteF32(writer, file->slowdown_plus);
    Writer_WriteF32(writer, file->slowdown);
    Writer_WriteU8(writer, file->clear_level);
    Writer_WriteBytes(
        writer, file->unknown.after_clear_level,
        sizeof(file->unknown.after_clear_level));
    Writer_WriteU32(writer, file->format_version);
    Writer_WriteU32(writer, file->exe_size);
    Writer_WriteU32(writer, file->exe_checksum);
    Writer_WriteBytes(writer, file->exe_version, sizeof(file->exe_version));
    Writer_WriteBytes(
        writer, file->unknown.after_exe_version,
        sizeof(file->unknown.after_exe_version));
    for (int32_t slot = 0; slot < M_SLOTS; slot++) {
        if (file->stages[slot] != nullptr) {
            M_WriteStage(writer, file->stages[slot]);
        }
    }
    for (int32_t slot = 0; slot < M_SLOTS; slot++) {
        if (file->stages[slot] != nullptr) {
            Writer_WriteBytes(
                writer, file->fps[slot], (size_t)file->fps_counts[slot]);
        }
    }
    return Writer_Result(writer);
}

// Compresses the data M_Write lays out, then seals it: fills the size,
// compressedSize and checksum fields and encrypts everything from
// compressedSize on, the inverse of M_Decrypt and M_Decompress. Appends
// the user section.
static RESULT M_Encode(const REPLAY_FILE *const file, WRITER *const out)
{
    WRITER plain;
    Writer_OpenBuffer(&plain, &g_HeapAllocator, nullptr);
    RESULT result = M_Write(&plain, file);
    if (!IS_OK(result)) {
        Result_Ignore(Writer_Close(&plain));
        return result;
    }
    size_t plain_size = Writer_Tell(&plain);
    WRITER packed;
    Writer_OpenBuffer(&packed, &g_HeapAllocator, nullptr);
    Lzss_Encode(plain.data + M_PLAIN_SIZE, plain_size - M_PLAIN_SIZE, &packed);
    size_t compressed_size = Writer_Tell(&packed);
    Writer_Seek(&plain, 0xc);
    Writer_WriteU32(&plain, (uint32_t)(compressed_size + M_PLAIN_SIZE));
    Writer_Seek(&plain, M_CIPHER_START);
    Writer_WriteU32(&plain, (uint32_t)compressed_size);
    uint32_t checksum = M_CHECKSUM_START;
    for (size_t i = M_KEY_OFFSET; i < M_PLAIN_SIZE; i++) {
        checksum += plain.data[i];
    }
    for (size_t i = 0; i < compressed_size; i++) {
        checksum += packed.data[i];
    }
    Writer_Seek(&plain, 0x10);
    Writer_WriteU32(&plain, checksum);
    uint8_t *const header = Writer_TakeBuffer(&plain, &plain_size);
    Result_Ignore(Writer_Close(&plain));
    uint8_t *const body = Writer_TakeBuffer(&packed, &compressed_size);
    Result_Ignore(Writer_Close(&packed));
    uint8_t key = header[M_KEY_OFFSET];
    for (size_t i = M_CIPHER_START; i < M_PLAIN_SIZE; i++) {
        header[i] = (uint8_t)(header[i] + key);
        key = (uint8_t)(key + 7);
    }
    for (size_t i = 0; i < compressed_size; i++) {
        body[i] = (uint8_t)(body[i] + key);
        key = (uint8_t)(key + 7);
    }
    Writer_WriteBytes(out, header, M_PLAIN_SIZE);
    Writer_WriteBytes(out, body, compressed_size);
    if (file->user_size > 0) {
        Writer_WriteBytes(out, file->user, (size_t)file->user_size);
    }
    Mem_Free(header);
    Mem_Free(body);
    return Writer_Result(out);
}

RESULT Replay_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    return M_Encode(file, writer);
}

RESULT Replay_Load(READER *const reader, REPLAY_FILE **const out)
{
    *out = nullptr;
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(size < M_PLAIN_SIZE, "replay header is too short");
    FAIL_IF(size > INT32_MAX, "replay exceeds its size range");
    uint8_t *const bytes = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    MUST(Reader_Result(reader));
    REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
    const RESULT result = M_Decode(bytes, size, Reader_GetName(reader), file);
    Mem_Free(bytes);
    if (!IS_OK(result)) {
        Replay_Free(file);
        return result;
    }
    *out = file;
    return OK;
}

void Replay_Summarize(const REPLAY_FILE *const file, REPLAY_SUMMARY *const out)
{
    memset(out, 0, sizeof(*out));
    out->shot = file->shot;
    out->difficulty = file->difficulty;
    out->spell_card = file->spell_card;
    out->score = file->score;
    out->slowdown = file->slowdown;
    memcpy(out->date, file->date, sizeof(out->date));
    memcpy(out->name, file->name, sizeof(out->name));
    const uint8_t *const card = file->spell_card_name;
    const uint8_t *const end = memchr(card, 0, sizeof(file->spell_card_name));
    const size_t length =
        end != nullptr ? (size_t)(end - card) : sizeof(file->spell_card_name);
    char *name = nullptr;
    if (Result_Ignore(Cp932_DecodeText((const char *)card, length, &name))) {
        snprintf(
            out->spell_card_name, sizeof(out->spell_card_name), "%s", name);
        Mem_Free(name);
    }
    for (int32_t i = 0; i < M_SLOTS; i++) {
        if (file->stages[i] != nullptr) {
            out->stages[i] = true;
            out->stage_scores[i] = file->stages[i]->score;
        }
    }
}

void Replay_Free(REPLAY_FILE *const file)
{
    if (file == nullptr) {
        return;
    }
    for (int32_t i = 0; i < M_SLOTS; i++) {
        if (file->stages[i] != nullptr) {
            Mem_Free(file->stages[i]->frames);
            Mem_Free(file->stages[i]);
        }
        Mem_Free(file->fps[i]);
    }
    Mem_Free(file->user);
    Mem_Free(file);
}

typedef struct {
    REPLAY_FILE *file;
    REPLAY_MODE mode;
    char *path;
    int32_t slot; // the stage being recorded or played, or -1
    int32_t frame;
    int32_t cursor; // the last frame recorded or played
    int32_t fps_cursor;
    int32_t frames_after_clear; // recorded once the stage clear started
    int32_t capacities[M_SLOTS];
    int32_t fps_capacities[M_SLOTS];
    bool past_end_logged;
    CHAIN_ELEM calc;
    CHAIN_ELEM start;
    CHAIN_ELEM restart;
} M_REPLAY;

static M_REPLAY *m_Replay;
static REPLAY_PLAYBACK m_Playback;

const REPLAY_PLAYBACK *const g_ReplayPlayback = &m_Playback;

// Returns whether the stage clear started, from which on neither playback
// nor recording, past three frames, goes on.
static bool M_IsStageClearing(void)
{
    return g_Gui->stage_clear.shown != 0;
}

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

static RESULT M_Load(M_REPLAY *const replay)
{
    size_t size;
    const uint8_t *const data = ReplayFiles_Find(replay->path, &size);
    FAIL_IF(data == nullptr, "no replay is kept for %s", replay->path);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    const RESULT result = Replay_Load(&reader, &replay->file);
    Reader_Close(&reader);
    MUST(result, "%s", replay->path);
    return OK;
}

// Returns the last stage present before the current one, or nullptr.
static REPLAY_STAGE *M_EarlierStage(const REPLAY_FILE *const file)
{
    REPLAY_STAGE *earlier = nullptr;
    for (int32_t i = 0; i < g_Session->run.stage; i++) {
        if (file->stages[i] != nullptr) {
            earlier = file->stages[i];
        }
    }
    return earlier;
}

static RESULT M_PlayAdded(void *const arg)
{
    M_REPLAY *const replay = arg;
    replay->frame = 0;
    replay->past_end_logged = false;
    replay->slot = -1;
    if (replay->file == nullptr) {
        MUST(M_Load(replay));
    }
    const int32_t stage_number = g_Session->run.stage;
    FAIL_IF(
        stage_number < STAGE_1 || stage_number >= STAGE_COUNT,
        "no replay stage %d", stage_number);
    const REPLAY_FILE *const file = replay->file;
    const REPLAY_STAGE *const stage = file->stages[stage_number];
    FAIL_IF(stage == nullptr, "replay has no stage %d", stage_number);
    replay->slot = stage_number;
    SESSION session = *g_Session;
    session.run.character = file->shot;
    // The original takes the shot type modulo 1.
    session.run.shot_type = 0;
    session.run.difficulty = file->difficulty;
    session.player.point_items_total = stage->point_items_total;
    session.rank.value = stage->rank;
    session.player.lives = (float)stage->lives;
    Session_DrawChecksumKeys();
    session.player.bombs = (float)stage->bombs;
    session.player.power = (float)stage->power;
    Session_DrawChecksumKeys();
    session.player.graze_total = stage->graze_total;
    replay->cursor = 0;
    session.player.power_item_combo = (int8_t)stage->power_item_combo;
    session.player.max_point_value = stage->max_point_value;
    // The original puts the replay's whole configuration in place.
    session.run.start_lives = file->config[M_CONFIG_LIVES];
    session.run.score_disabled = file->config[M_CONFIG_SCORE_DISABLED] != 0;
    session.stats.spell_cards_captured = stage->spell_cards;
    session.player.extends = stage->point_extends;
    session.player.next_extend_items = stage->next_extend_points;
    session.gauge.value = stage->gauge;
    session.night.clock = stage->clock;
    session.run.replay_clear_level = file->clear_level;
    replay->fps_cursor = 0;
    replay->frames_after_clear = 0;
    const REPLAY_STAGE *const earlier = M_EarlierStage(file);
    if (earlier != nullptr) {
        session.score.value = (uint32_t)earlier->score;
        session.score.shown = session.score.value;
    }
    Session_Restore(&session);
    Random_RestoreSeed(stage->rng_seed);
    return OK;
}

// Builds the th08.cfg-shaped config the original records, as
// replay/th08/retail_port.c's m_Config holds the same bytes: the shipped
// pad mapping and thresholds, which the port does not keep per game, and
// the settings it does keep, with lives at M_CONFIG_LIVES and slowdown at
// M_CONFIG_SCORE_DISABLED.
static void M_BuildConfig(
    uint8_t config[M_CONFIG_SIZE], const uint8_t lives, const bool slowdown)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "replay config");
    // Shoot, bomb, focus, menu, up, down, left, right, skip.
    const int16_t buttons[] = { 0, 1, 2, 4, -1, -1, -1, -1, 3 };
    for (size_t i = 0; i < ARRAY_SIZE(buttons); i++) {
        Writer_WriteI16(&writer, buttons[i]);
    }
    Writer_WriteU16(&writer, 0);
    Writer_WriteU32(&writer, 0x80001); // version
    Writer_WriteI16(&writer, 600); // pad threshold x
    Writer_WriteI16(&writer, 600); // pad threshold y
    Writer_WriteU8(&writer, lives);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->bombs);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->color);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->music);
    Writer_WriteU8(&writer, g_Settings->sound ? 1 : 0);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->difficulty);
    Writer_WriteU8(&writer, 1); // windowed
    Writer_WriteU8(&writer, 0); // frame skip
    Writer_WriteU8(&writer, (uint8_t)g_Settings->effects_quality);
    Writer_WriteU8(&writer, slowdown ? 1 : 0);
    Writer_WriteU8(&writer, g_Settings->shoot_focuses ? 1 : 0);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->bgm_volume);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->se_volume);
    for (int32_t i = 0; i < 15; i++) {
        Writer_WriteU8(&writer, 0);
    }
    Writer_WriteU32(&writer, 1); // flags: color-add emulation
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    ASSERT(size == M_CONFIG_SIZE);
    memcpy(config, bytes, M_CONFIG_SIZE);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Result_Ignore(Writer_Close(&writer));
}

// Returns whether shot cleared stage without continues on Easy, Normal,
// Hard or Lunatic.
static bool M_HasCleared(const int32_t shot, const int32_t stage)
{
    const uint16_t *const cleared = g_Progress->clears[shot].no_continues;
    for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
        if ((cleared[difficulty] & 1u << stage) != 0) {
            return true;
        }
    }
    return false;
}

// Returns 2 once shot cleared 6B or for a character alone, 1 once it
// cleared 6A, else 0.
static uint8_t M_ClearLevel(const int32_t shot)
{
    if (shot >= M_TEAM_COUNT || M_HasCleared(shot, STAGE_6B)) {
        return 2;
    }
    return M_HasCleared(shot, STAGE_6A) ? 1 : 0;
}

static REPLAY_FILE *M_NewFile(void)
{
    REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
    file->shot = g_Session->run.character;
    file->sub_version = M_SUB_VERSION;
    file->version_byte = M_VERSION_BYTE;
    memcpy(file->exe_version, "0100d", 6);
    file->exe_size = EXE_SIZE;
    file->exe_checksum = EXE_CHECKSUM;
    file->in_practice = g_Session->run.in_practice;
    file->spell_card = g_Session->run.in_spell_card_practice
        ? g_Session->run.practice_spell_card
        : -1;
    file->clear_level = M_ClearLevel(g_Session->run.character);
    file->difficulty = (uint8_t)g_Session->run.difficulty;
    // The original copies four bytes of "NO NAME".
    memcpy(file->name, "NO N", 4);
    M_BuildConfig(
        file->config, g_Session->run.start_lives,
        g_Session->run.score_disabled);
    return file;
}

static RESULT M_RecordAdded(void *const arg)
{
    M_REPLAY *const replay = arg;
    replay->frame = 0;
    const int32_t slot = g_Session->run.stage;
    FAIL_IF(slot < STAGE_1 || slot >= STAGE_COUNT, "no replay stage %d", slot);
    if (replay->file == nullptr) {
        replay->file = M_NewFile();
    } else {
        REPLAY_STAGE *const earlier = M_EarlierStage(replay->file);
        if (earlier != nullptr) {
            earlier->score = (int32_t)g_Session->score.value;
        }
    }
    REPLAY_FILE *const file = replay->file;
    if (file->stages[slot] != nullptr) {
        Mem_Free(file->stages[slot]->frames);
        Mem_Free(file->stages[slot]);
    }
    Mem_Free(file->fps[slot]);
    file->fps[slot] = nullptr;
    file->fps_counts[slot] = 0;
    replay->capacities[slot] = 0;
    replay->fps_capacities[slot] = 0;
    REPLAY_STAGE *const stage = Mem_AllocZ(sizeof(REPLAY_STAGE));
    file->stages[slot] = stage;
    replay->slot = slot;
    stage->graze_total = g_Session->player.graze_total;
    stage->bombs = (uint8_t)X87_Ftol(g_Session->player.bombs);
    stage->lives = (uint8_t)X87_Ftol(g_Session->player.lives);
    stage->power = (uint8_t)X87_Ftol(g_Session->player.power);
    stage->rank = (uint8_t)g_Session->rank.value;
    stage->point_items_total = g_Session->player.point_items_total;
    stage->rng_seed = g_Session->run.rng_seed;
    stage->power_item_combo = (uint8_t)g_Session->player.power_item_combo;
    stage->spell_cards = (uint8_t)g_Session->stats.spell_cards_captured;
    stage->point_extends = g_Session->player.extends;
    stage->next_extend_points = g_Session->player.next_extend_items;
    stage->gauge = g_Session->gauge.value;
    stage->clock = g_Session->night.clock;
    stage->max_point_value = g_Session->player.max_point_value;
    replay->cursor = 0;
    replay->fps_cursor = 0;
    stage->frames = M_Grow(
        stage->frames, &replay->capacities[slot], 1, sizeof(REPLAY_FRAME));
    stage->frames[0] = (REPLAY_FRAME) {};
    stage->frame_count = 1;
    replay->frames_after_clear = 0;
    return OK;
}

// Restarts the count of random numbers for the calc.
static CHAIN_STATUS M_Start(void *const arg)
{
    Random_ResetGenerated();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Record(void *const arg)
{
    M_REPLAY *const replay = arg;
    if (!g_Session->run.playing) {
        return CHAIN_CONTINUE;
    }
    Buttons_TakeLive();
    if (g_Session->run.score_disabled) {
        return CHAIN_CONTINUE;
    }
    if (M_IsStageClearing()) {
        if (replay->frames_after_clear >= M_FRAMES_AFTER_CLEAR) {
            return CHAIN_CONTINUE;
        }
        replay->frames_after_clear++;
    }
    const int32_t slot = replay->slot;
    REPLAY_FILE *const file = replay->file;
    REPLAY_STAGE *const stage = file->stages[slot];
    replay->cursor++;
    stage->frames = M_Grow(
        stage->frames, &replay->capacities[slot], replay->cursor + 1,
        sizeof(REPLAY_FRAME));
    stage->frames[replay->cursor] = (REPLAY_FRAME) { g_Buttons->word };
    stage->frame_count = replay->cursor + 1;
    if (replay->frame % M_FPS_FRAMES == 0) {
        // Each sample also writes the byte after it, which the next
        // sample overwrites.
        file->fps[slot] = M_Grow(
            file->fps[slot], &replay->fps_capacities[slot],
            replay->fps_cursor + 2, 1);
        file->fps[slot][replay->fps_cursor] = M_RECORD_FPS;
        file->fps[slot][replay->fps_cursor + 1] = M_RECORD_FPS;
        file->fps_counts[slot] = replay->fps_cursor + 2;
        replay->fps_cursor++;
    }
    replay->frame++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Play(void *const arg)
{
    M_REPLAY *const replay = arg;
    if (replay->slot < 0 || !g_Session->run.playing
        || g_Session->run.score_disabled || M_IsStageClearing()) {
        return CHAIN_CONTINUE;
    }
    const int32_t slot = replay->slot;
    const REPLAY_FILE *const file = replay->file;
    const REPLAY_STAGE *const stage = file->stages[slot];
    if (replay->cursor < stage->frame_count) {
        Buttons_Play(stage->frames[replay->cursor].buttons);
        replay->cursor++;
    } else {
        // The original reads on into whatever follows the stage.
        if (!replay->past_end_logged) {
            LOG_WARNING("replay stage %d has no more frames", slot);
            replay->past_end_logged = true;
        }
        Buttons_Play(0);
    }
    // Each sample restores the byte after the current one, the rate 30
    // calcs later. Past the last byte the rate stays.
    if (replay->frame % M_FPS_FRAMES == 0) {
        if (replay->fps_cursor + 1 < file->fps_counts[slot]) {
            const uint8_t fps = file->fps[slot][replay->fps_cursor + 1];
            m_Playback.fps = fps & 0x7f;
            m_Playback.fps_warning = (fps & 0x80) != 0;
        }
        replay->fps_cursor++;
    }
    replay->frame++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Restart(void *const arg)
{
    const M_REPLAY *const replay = arg;
    if (replay->slot < 0 || !g_Session->run.playing || M_IsStageClearing()) {
        return CHAIN_CONTINUE;
    }
    if (Gui_IsMsgRunning() && Gui_IsMsgSkippable() && replay->frame % 3 != 2) {
        return CHAIN_RESTART;
    }
    if (m_Playback.speed == REPLAY_SPEED_FAST && !g_Session->fight.boss
        && replay->frame % 5 != 4) {
        return CHAIN_RESTART;
    }
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    M_REPLAY *const replay = arg;
    Chain_Remove(&replay->restart);
    Chain_Remove(&replay->start);
    Replay_Free(replay->file);
    Mem_Free(replay->path);
    Mem_Free(replay);
    m_Replay = nullptr;
}

// Returns whether file was recorded with the current config, which the
// original asks only outside practice and Extra.
static bool M_HasCurrentConfig(const REPLAY_FILE *const file)
{
    uint8_t config[M_CONFIG_SIZE];
    M_BuildConfig(config, (uint8_t)g_Settings->lives, g_Settings->slowdown);
    return g_Session->run.in_practice
        || g_Session->run.difficulty >= DIFFICULTY_EXTRA
        || memcmp(config, file->config, M_CONFIG_SIZE) == 0;
}

// Fills in what SaveReplay stores as it writes file, with new keys drawn
// from the gameplay RNG, then writes it.
static RESULT M_WriteFile(
    REPLAY_FILE *const file, const int32_t slot,
    const REPLAY_SAVE_INFO *const info, WRITER *const writer)
{
    file->stages[slot]->score = (int32_t)g_Session->score.value;
    file->score = g_Session->score.shown;
    if (file->spell_card >= 0 && file->spell_card < SPELL_CARD_COUNT) {
        const SPELL_CARD_HISTORY *const card =
            &g_Progress->spell_cards[file->spell_card];
        memcpy(file->spell_card_name, card->name, sizeof(card->name));
    }
    file->slowdown = info->slowdown;
    file->saved = 1;
    snprintf(file->name, sizeof(file->name), "%s", info->name);
    memcpy(file->date, info->date, sizeof(file->date));
    file->random[0] = (uint8_t)(Random_U16InRange(0x80) + 0x40);
    file->random[1] = (uint8_t)Random_U16InRange(0x100);
    file->random[2] = (uint8_t)Random_U16InRange(0x100);
    file->slowdown_plus = file->slowdown + 1.12f;
    file->format_version = M_FORMAT_VERSION;
    return Replay_Write(writer, file);
}

RESULT Replay_Register(const REPLAY_MODE mode, const char *const path)
{
    FAIL_IF(
        mode != REPLAY_RECORD && mode != REPLAY_PLAY, "unknown replay mode %d",
        mode);
    Buttons_ClearPlay();
    if (m_Replay != nullptr) {
        if (mode == REPLAY_RECORD) {
            Result_Ignore(M_RecordAdded(m_Replay));
            return OK;
        }
        return M_PlayAdded(m_Replay);
    }
    FAIL_IF(mode == REPLAY_PLAY && path == nullptr, "replay path is missing");
    M_REPLAY *const replay = Mem_AllocZ(sizeof(M_REPLAY));
    m_Replay = replay;
    replay->mode = mode;
    replay->path = path != nullptr ? Mem_Dup(path, strlen(path) + 1) : nullptr;
    if (mode == REPLAY_RECORD) {
        Chain_InitElem(&replay->calc, M_Record, replay);
        replay->calc.added = M_RecordAdded;
        replay->calc.deleted = M_Deleted;
        MUST(Chain_AddCalc(&replay->calc, M_RECORD_PRIORITY));
        Chain_InitElem(&replay->start, M_Start, replay);
        MUST(Chain_AddCalc(&replay->start, M_START_PRIORITY));
        Random_ResetGenerated();
        return OK;
    }
    Chain_InitElem(&replay->calc, M_Play, replay);
    replay->calc.added = M_PlayAdded;
    replay->calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&replay->calc, M_PLAY_PRIORITY));
    Chain_InitElem(&replay->restart, M_Restart, replay);
    return Chain_AddCalc(&replay->restart, M_RESTART_PRIORITY);
}

void Replay_EndStage(void)
{
    M_REPLAY *const replay = m_Replay;
    if (replay == nullptr || replay->mode != REPLAY_RECORD) {
        return;
    }
    REPLAY_STAGE *const stage = replay->file->stages[replay->slot];
    replay->cursor++;
    stage->frames = M_Grow(
        stage->frames, &replay->capacities[replay->slot], replay->cursor + 3,
        sizeof(REPLAY_FRAME));
    for (int32_t i = stage->frame_count; i < replay->cursor + 3; i++) {
        stage->frames[i] = (REPLAY_FRAME) {};
    }
    stage->frames[replay->cursor] = (REPLAY_FRAME) {};
    // The original sets the end of the session's stage, which a stage
    // clear already moved on: only a stage that ends without one keeps
    // the empty frame, and two words after it.
    if (g_Session->run.stage == replay->slot) {
        stage->frame_count = replay->cursor + 3;
    }
}

void Replay_Discard(void)
{
    if (m_Replay != nullptr) {
        Chain_Remove(&m_Replay->calc);
    }
}

void Replay_Reset(void)
{
    memset(&m_Playback, 0, sizeof(m_Playback));
    m_Playback.fps = 60;
}

void Replay_SetSpeed(const REPLAY_SPEED speed)
{
    m_Playback.speed = speed;
}

bool Replay_HasStage(const int32_t stage)
{
    ASSERT(stage >= STAGE_1 && stage < STAGE_COUNT);
    const M_REPLAY *const replay = m_Replay;
    return replay != nullptr && replay->mode == REPLAY_PLAY
        && replay->file != nullptr && replay->file->stages[stage] != nullptr;
}

bool Replay_IsPractice(void)
{
    const M_REPLAY *const replay = m_Replay;
    return replay != nullptr && replay->mode == REPLAY_PLAY
        && replay->file != nullptr && replay->file->in_practice;
}

RESULT Replay_Save(WRITER *const writer, const REPLAY_SAVE_INFO *const info)
{
    M_REPLAY *const replay = m_Replay;
    if (replay == nullptr) {
        return OK;
    }
    REPLAY_FILE *const file = replay->file;
    RESULT result = OK;
    if (replay->mode == REPLAY_RECORD && M_HasCurrentConfig(file)
        && file->config[M_CONFIG_SCORE_DISABLED] == 0) {
        Replay_EndStage();
        result = M_WriteFile(file, replay->slot, info, writer);
    }
    Chain_Remove(&replay->calc);
    return result;
}
