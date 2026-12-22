#include "th07/replay.h"

#include "th07/buttons.h"
#include "th07/gui.h"
#include "th07/player.h"
#include "th07/session.h"
#include "th07/settings.h"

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

#define M_PLAIN_SIZE 0x54
#define M_FILL_OFFSET 0xc
#define M_KEY_OFFSET 0xd
#define M_CIPHER_START 0x10
#define M_HEADER_SIZE 0xe8
#define M_STAGE_HEADER_SIZE 0x2c
#define M_FRAME_SIZE 4
#define M_DATE_SIZE 6
#define M_VERSION 0x1100
#define M_VERSION_BYTE 0x62
#define M_SUB_VERSION 0x100
#define M_FORMAT_VERSION 30
#define M_CHECKSUM_START 0x3f000318u
#define M_CONFIG_SCORE_DISABLED 0x25
// SaveReplay packs the data from a buffer of 1 MiB.
#define M_MAX_DATA_SIZE 0x100000

typedef struct {
    uint32_t size;
    uint32_t compressed_size;
    uint32_t data_size;
    uint32_t stages[7];
    uint32_t fps[7];
} M_LAYOUT;

#define M_PLAY_PRIORITY 5
#define M_MARK_PRIORITY 6
#define M_RECORD_PRIORITY 16
#define M_RESTART_PRIORITY 17
#define M_DRAW_PRIORITY 14
#define M_FPS_FRAMES 30
// The port runs at the rate the original aims for and keeps no clock
// streak, so recording stores 60 without the fast clock bit.
#define M_RECORD_FPS 60
#define M_CONFIG_LIVES 0x1c
#define M_CONFIG_SLOWDOWN 0x25
#define M_CONFIG_SIZE 0x38
#define M_BORDER_PLUS 50000
#define M_STAGE_HEADER_WORDS 11 // a stage header's size in frames

typedef struct {
    REPLAY_FILE *file;
    REPLAY_MODE mode;
    char *path;
    int32_t frame;
    int32_t cursor;
    int32_t fps_cursor;
    int32_t capacities[8];
    int32_t fps_capacities[8];
    uint16_t events;
    bool fix_desync;
    bool early_events; // with fix_desync, see M_HasEarlyEvents
    bool past_end_logged;
    bool skip_record; // with input_lag, the stage's first calc is unrecorded
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    CHAIN_ELEM restart;
    CHAIN_ELEM mark;
} M_REPLAY;

static M_REPLAY *m_Replay;
static REPLAY_PLAYBACK m_Playback;
static bool m_PauseMarked; // the next calc marks a pause event

const REPLAY_PLAYBACK *const g_ReplayPlayback = &m_Playback;

static RESULT M_Decrypt(uint8_t *const bytes, const size_t size)
{
    FAIL_IF(memcmp(bytes, "T7RP", 4) != 0, "invalid replay magic");
    const uint16_t version = (uint16_t)(bytes[4] | bytes[5] << 8);
    FAIL_IF(version != M_VERSION, "unsupported replay version 0x%x", version);
    uint8_t key = bytes[M_KEY_OFFSET];
    for (size_t i = M_CIPHER_START; i < size; i++) {
        bytes[i] = (uint8_t)(bytes[i] - key);
        key = (uint8_t)(key + 7);
    }
    uint32_t checksum = M_CHECKSUM_START;
    for (size_t i = M_KEY_OFFSET; i < size; i++) {
        checksum += bytes[i];
    }
    const uint32_t expected = (uint32_t)bytes[8] | (uint32_t)bytes[9] << 8
        | (uint32_t)bytes[10] << 16 | (uint32_t)bytes[11] << 24;
    FAIL_IF(checksum != expected, "replay checksum does not match");
    return OK;
}

static RESULT M_ReadLayout(
    const uint8_t *const bytes, const size_t size, M_LAYOUT *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, M_PLAIN_SIZE, nullptr);
    Reader_Seek(&reader, 0x10);
    out->size = Reader_ReadU32(&reader);
    out->compressed_size = Reader_ReadU32(&reader);
    out->data_size = Reader_ReadU32(&reader);
    for (int32_t i = 0; i < 7; i++) {
        out->stages[i] = Reader_ReadU32(&reader);
    }
    for (int32_t i = 0; i < 7; i++) {
        out->fps[i] = Reader_ReadU32(&reader);
    }
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->compressed_size != size - M_PLAIN_SIZE,
        "replay compressed size does not match the file");
    FAIL_IF(
        out->data_size < M_HEADER_SIZE - M_PLAIN_SIZE
            || out->data_size > M_MAX_DATA_SIZE
            || out->size != out->data_size + M_PLAIN_SIZE,
        "replay data size is invalid");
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
    size_t decoded;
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
    size_t end = layout->size;
    for (int32_t i = 0; i < 7; i++) {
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
    stage->cherry = Reader_ReadI32(reader);
    stage->cherry_max = Reader_ReadI32(reader);
    stage->cherry_plus = Reader_ReadI32(reader);
    stage->graze_total = Reader_ReadI32(reader);
    stage->point_extends = Reader_ReadI32(reader);
    stage->next_extend_points = Reader_ReadI32(reader);
    stage->rng_seed = Reader_ReadU16(reader);
    stage->power = Reader_ReadU8(reader);
    stage->lives = Reader_ReadU8(reader);
    stage->bombs = Reader_ReadU8(reader);
    stage->rank = Reader_ReadU8(reader);
    stage->power_item_combo = Reader_ReadU8(reader);
    stage->spell_cards = Reader_ReadU8(reader);
    Reader_Skip(reader, 4);
    stage->frame_count = (int32_t)(Reader_Remaining(reader) / M_FRAME_SIZE);
    stage->frames =
        Mem_AllocArr((size_t)stage->frame_count, sizeof(REPLAY_FRAME));
    for (int32_t i = 0; i < stage->frame_count; i++) {
        stage->frames[i].buttons = Reader_ReadU16(reader);
        stage->frames[i].events = Reader_ReadU16(reader);
    }
    return Reader_Result(reader);
}

static RESULT M_ReadSlot(
    READER *const reader, const M_LAYOUT *const layout, const int32_t slot,
    REPLAY_FILE *const file)
{
    const uint32_t stage = layout->stages[slot - 1];
    const uint32_t fps = layout->fps[slot - 1];
    FAIL_IF(
        stage < M_HEADER_SIZE || stage >= layout->size || fps < M_HEADER_SIZE
            || fps >= layout->size,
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

static RESULT M_Read(
    READER *const reader, const M_LAYOUT *const layout, REPLAY_FILE *const file)
{
    Reader_Seek(reader, M_FILL_OFFSET);
    file->random[2] = Reader_ReadU8(reader);
    file->random[0] = Reader_ReadU8(reader);
    Reader_Seek(reader, M_PLAIN_SIZE);
    file->random[1] = Reader_ReadU8(reader);
    Reader_Seek(reader, 0x56);
    file->shot = Reader_ReadU8(reader);
    file->difficulty = Reader_ReadU8(reader);
    FAIL_IF(file->shot > 5, "invalid replay shot %u", file->shot);
    FAIL_IF(
        file->difficulty > DIFFICULTY_PHANTASM, "invalid replay difficulty %u",
        file->difficulty);
    Reader_ReadBytes(reader, file->date, M_DATE_SIZE);
    file->date[M_DATE_SIZE] = '\0';
    for (size_t i = 0; file->date[i] != '\0'; i++) {
        FAIL_IF((uint8_t)file->date[i] > 0x7f, "replay date is not ASCII");
    }
    char name_bytes[12];
    Reader_ReadBytes(reader, name_bytes, sizeof(name_bytes));
    size_t name_size = 0;
    while (name_size < sizeof(name_bytes) && name_bytes[name_size] != '\0') {
        name_size++;
    }
    char *name;
    MUST(Cp932_Decode(name_bytes, name_size, &name), "replay name");
    memcpy(file->name, name, strlen(name) + 1);
    Mem_Free(name);
    Reader_Skip(reader, 2);
    file->score = Reader_ReadU32(reader);
    Reader_ReadBytes(reader, file->config, sizeof(file->config));
    FAIL_IF(
        file->config[M_CONFIG_SCORE_DISABLED] != 0,
        "replay was recorded with scores disabled");
    Reader_Skip(reader, 0x24);
    file->slowdown = Reader_ReadF32(reader);
    Reader_Skip(reader, 8);
    file->exe_size = Reader_ReadU32(reader);
    file->exe_checksum = Reader_ReadU32(reader);
    Reader_ReadBytes(reader, file->exe_version, sizeof(file->exe_version));
    file->exe_version[sizeof(file->exe_version) - 1] = '\0';
    MUST(Reader_Result(reader));
    bool any_stage = false;
    for (int32_t slot = 1; slot <= 7; slot++) {
        if (layout->stages[slot - 1] != 0 || layout->fps[slot - 1] != 0) {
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
    M_LAYOUT layout;
    MUST(M_ReadLayout(bytes, size, &layout));
    uint8_t *const data = Mem_Alloc(layout.size);
    RESULT result = M_Decompress(bytes, &layout, data);
    if (IS_OK(result)) {
        READER reader;
        Reader_OpenBuffer(&reader, data, layout.size, name);
        result = M_Read(&reader, &layout, file);
        Reader_Close(&reader);
    }
    Mem_Free(data);
    return result;
}

static void M_WriteStage(WRITER *const writer, const REPLAY_STAGE *const stage)
{
    Writer_WriteI32(writer, stage->score);
    Writer_WriteI32(writer, stage->point_items_total);
    Writer_WriteI32(writer, stage->cherry);
    Writer_WriteI32(writer, stage->cherry_max);
    Writer_WriteI32(writer, stage->cherry_plus);
    Writer_WriteI32(writer, stage->graze_total);
    Writer_WriteI32(writer, stage->point_extends);
    Writer_WriteI32(writer, stage->next_extend_points);
    Writer_WriteU16(writer, stage->rng_seed);
    Writer_WriteU8(writer, stage->power);
    Writer_WriteU8(writer, stage->lives);
    Writer_WriteU8(writer, stage->bombs);
    Writer_WriteU8(writer, stage->rank);
    Writer_WriteU8(writer, stage->power_item_combo);
    Writer_WriteU8(writer, stage->spell_cards);
    Writer_WriteU32(writer, 0);
    for (int32_t i = 0; i < stage->frame_count; i++) {
        Writer_WriteU16(writer, stage->frames[i].buttons);
        Writer_WriteU16(writer, stage->frames[i].events);
    }
}

// Writes the header and every present slot's stage and frame rates, as
// SaveReplay lays out the data before it is compressed. Leaves the
// checksum and compressedSize fields zero, for M_Encode to fill once the
// data is compressed.
static RESULT M_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    const uint8_t *const random = file->random;
    uint32_t stage_offsets[7] = {};
    uint32_t fps_offsets[7] = {};
    size_t offset = M_HEADER_SIZE;
    for (int32_t slot = 1; slot <= 7; slot++) {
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
        stage_offsets[slot - 1] = (uint32_t)offset;
        offset += stage_size;
    }
    for (int32_t slot = 1; slot <= 7; slot++) {
        if (file->stages[slot] == nullptr) {
            continue;
        }
        FAIL_IF(
            offset > UINT32_MAX
                || (size_t)file->fps_counts[slot] > UINT32_MAX - offset,
            "replay exceeds its offset range");
        fps_offsets[slot - 1] = (uint32_t)offset;
        offset += (size_t)file->fps_counts[slot];
    }
    FAIL_IF(
        offset < M_PLAIN_SIZE || offset - M_PLAIN_SIZE > M_MAX_DATA_SIZE,
        "replay data exceeds its size range");

    char *name;
    MUST(Cp932_Encode(file->name, strlen(file->name), &name), "replay name");
    const size_t name_size = strlen(name);
    if (name_size > 12) {
        Mem_Free(name);
        return FAIL("replay name exceeds twelve CP932 bytes");
    }
    uint8_t name_bytes[12] = {};
    memcpy(name_bytes, name, name_size);
    Mem_Free(name);

    Writer_WriteBytes(writer, "T7RP", 4);
    Writer_WriteU16(writer, M_VERSION);
    Writer_WriteU16(writer, 0);
    Writer_WriteU32(writer, 0);
    Writer_WriteU8(writer, random[2]);
    Writer_WriteU8(writer, random[0]);
    Writer_WriteU16(writer, 0);
    Writer_WriteU32(writer, (uint32_t)offset);
    Writer_WriteU32(writer, 0);
    Writer_WriteU32(writer, (uint32_t)(offset - M_PLAIN_SIZE));
    for (int32_t i = 0; i < 7; i++) {
        Writer_WriteU32(writer, stage_offsets[i]);
    }
    for (int32_t i = 0; i < 7; i++) {
        Writer_WriteU32(writer, fps_offsets[i]);
    }
    Writer_WriteU8(writer, random[1]);
    Writer_WriteU8(writer, M_VERSION_BYTE);
    Writer_WriteU8(writer, file->shot);
    Writer_WriteU8(writer, file->difficulty);
    Writer_WriteBytes(writer, file->date, M_DATE_SIZE);
    Writer_WriteBytes(writer, name_bytes, sizeof(name_bytes));
    Writer_WriteU16(writer, M_SUB_VERSION);
    Writer_WriteU32(writer, file->score);
    Writer_WriteBytes(writer, file->config, sizeof(file->config));
    uint8_t pad[0x20] = {};
    Writer_WriteBytes(writer, pad, sizeof(pad));
    Writer_WriteF32(writer, file->slowdown + 1.12f);
    Writer_WriteF32(writer, file->slowdown);
    Writer_WriteF32(writer, file->slowdown + 2.34f);
    Writer_WriteU32(writer, M_FORMAT_VERSION);
    Writer_WriteU32(writer, file->exe_size);
    Writer_WriteU32(writer, file->exe_checksum);
    Writer_WriteBytes(writer, file->exe_version, sizeof(file->exe_version));
    Writer_WriteU16(writer, 0);
    for (int32_t slot = 1; slot <= 7; slot++) {
        if (file->stages[slot] != nullptr) {
            M_WriteStage(writer, file->stages[slot]);
        }
    }
    for (int32_t slot = 1; slot <= 7; slot++) {
        if (file->stages[slot] != nullptr) {
            Writer_WriteBytes(
                writer, file->fps[slot], (size_t)file->fps_counts[slot]);
        }
    }
    return Writer_Result(writer);
}

// Compresses the data M_Write lays out, then seals it: fills the
// compressedSize and checksum fields and encrypts everything from the key
// on, the inverse of M_Decrypt and M_Decompress.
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
    Writer_Seek(&plain, 20);
    Writer_WriteU32(&plain, (uint32_t)compressed_size);
    uint32_t checksum = M_CHECKSUM_START;
    for (size_t i = M_KEY_OFFSET; i < M_PLAIN_SIZE; i++) {
        checksum += plain.data[i];
    }
    for (size_t i = 0; i < compressed_size; i++) {
        checksum += packed.data[i];
    }
    Writer_Seek(&plain, 8);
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
    Mem_Free(header);
    Mem_Free(body);
    return Writer_Result(out);
}

// Extra and Phantasm share slot 7.
static int32_t M_Slot(void)
{
    return g_Session->run.stage >= STAGE_EXTRA //
        ? STAGE_EXTRA
        : g_Session->run.stage;
}

static bool M_IsReady(const M_REPLAY *const replay)
{
    return replay->file != nullptr && g_Session->run.stage >= STAGE_1
        && g_Session->run.stage <= STAGE_PHANTASM
        && replay->file->stages[M_Slot()] != nullptr;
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

static bool M_BombPressed(const REPLAY_FRAME *const frames, const int32_t i)
{
    return Buttons_DecodeWord(frames[i].buttons).bomb
        && !Buttons_DecodeWord(frames[i - 1].buttons).bomb;
}

// Returns whether more bombs of file start on the frame of their press
// than on the frame after, where the original records them. Such a file
// comes from the original with VsyncPatch rev4, which has gameplay act on
// the buttons in the calc that reads them and skips each stage's first
// recorded calc.
static bool M_HasEarlyEvents(const REPLAY_FILE *const file)
{
    int32_t early = 0;
    int32_t late = 0;
    for (size_t slot = 0; slot < ARRAY_SIZE(file->stages); slot++) {
        const REPLAY_STAGE *const stage = file->stages[slot];
        if (stage == nullptr) {
            continue;
        }
        // The first and the last two frames hold uninitialized events.
        for (int32_t i = 2; i < stage->frame_count - 2; i++) {
            if ((stage->frames[i].events & REPLAY_EVENT_BOMB) == 0) {
                continue;
            }
            if (M_BombPressed(stage->frames, i)) {
                early++;
            } else if (M_BombPressed(stage->frames, i - 1)) {
                late++;
            }
        }
    }
    return early > late;
}

static RESULT M_PlayAdded(void *const arg)
{
    M_REPLAY *const replay = arg;
    replay->frame = 0;
    replay->past_end_logged = false;
    if (replay->file == nullptr) {
        MUST(M_Load(replay));
        replay->early_events =
            replay->fix_desync && M_HasEarlyEvents(replay->file);
    }
    const int32_t stage_number = g_Session->run.stage;
    FAIL_IF(
        stage_number < 1 || stage_number > 8, "no replay stage %d",
        stage_number);
    const REPLAY_FILE *const file = replay->file;
    const REPLAY_STAGE *const stage = file->stages[M_Slot()];
    FAIL_IF(stage == nullptr, "replay has no slot %d", M_Slot());
    SESSION session = *g_Session;
    session.run.character = file->shot / 2;
    session.run.shot_type = file->shot % 2;
    session.run.shot_index = file->shot;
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
    session.cherry.value = stage->cherry + session.cherry.offset;
    session.cherry.max = stage->cherry_max + session.cherry.offset;
    session.cherry.plus = stage->cherry_plus + session.cherry.offset;
    const bool border =
        session.cherry.plus >= session.cherry.offset + M_BORDER_PLUS;
    if (border) {
        session.cherry.plus = session.cherry.offset + M_BORDER_PLUS;
    }
    Session_Restore(&session);
    if (border) {
        Player_StartBorder();
    }
    session = *g_Session;
    // The original puts the replay's whole configuration in place.
    session.run.start_lives = file->config[M_CONFIG_LIVES];
    session.run.score_disabled = file->config[M_CONFIG_SLOWDOWN] != 0;
    // Unlike th06's, th07's seed change leaves generated counting.
    Random_RestoreSeed(stage->rng_seed);
    session.stats.spell_cards_captured = stage->spell_cards;
    session.player.extends = stage->point_extends;
    session.player.next_extend_items = stage->next_extend_points;
    replay->fps_cursor = 0;
    if (stage_number >= 2 && stage_number <= 6
        && file->stages[stage_number - 1] != nullptr) {
        session.score.value = (uint32_t)file->stages[stage_number - 1]->score;
        session.score.shown = session.score.value;
    }
    Session_Restore(&session);
    return OK;
}

// Builds the th07.cfg-shaped config the original records, as
// replay/th07/launcher.c's M_WriteConfig does for the same bytes: the
// shipped key mapping and the pad thresholds, which the port does not
// keep per-game, and the settings it does keep, with lives at
// M_CONFIG_LIVES and score_disabled at M_CONFIG_SLOWDOWN.
static void M_BuildConfig(
    uint8_t config[M_CONFIG_SIZE], const uint8_t lives,
    const bool score_disabled)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "replay config");
    // Shoot, bomb, focus, menu, up, down, left, right, skip.
    const int16_t buttons[] = { 0, 1, 2, 4, -1, -1, -1, -1, 3 };
    for (size_t i = 0; i < ARRAY_SIZE(buttons); i++) {
        Writer_Write(&writer, &buttons[i]);
    }
    Writer_WriteU16(&writer, 0);
    Writer_WriteU32(&writer, 0x70002); // version
    Writer_WriteI16(&writer, 600); // pad threshold x
    Writer_WriteI16(&writer, 600); // pad threshold y
    Writer_WriteU8(&writer, lives);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->bombs);
    Writer_WriteU8(&writer, 0); // 32-bit color
    Writer_WriteU8(&writer, (uint8_t)g_Settings->music);
    Writer_WriteU8(&writer, g_Settings->sound ? 1 : 0);
    Writer_WriteU8(&writer, (uint8_t)g_Settings->difficulty);
    Writer_WriteU8(&writer, 1); // windowed
    Writer_WriteU8(&writer, 0); // frame skip
    Writer_WriteU8(&writer, (uint8_t)g_Settings->effects_quality);
    Writer_WriteU8(&writer, score_disabled ? 1 : 0);
    Writer_WriteU8(&writer, g_Settings->shoot_focuses ? 1 : 0);
    for (int i = 0; i < 13; i++) {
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

static RESULT M_RecordAdded(void *const arg)
{
    M_REPLAY *const replay = arg;
    replay->frame = 0;
    const int32_t stage_number = g_Session->run.stage;
    FAIL_IF(
        stage_number < 1 || stage_number > 8, "no replay stage %d",
        stage_number);
    if (replay->file == nullptr) {
        REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
        replay->file = file;
        file->shot = g_Session->run.shot_index;
        file->difficulty = (uint8_t)g_Session->run.difficulty;
        // The original copies four bytes of "NO NAME".
        memcpy(file->name, "NO N", 4);
        memcpy(file->exe_version, "0100b", 6);
        file->exe_size = EXE_SIZE;
        file->exe_checksum = EXE_CHECKSUM;
        M_BuildConfig(
            file->config, g_Session->run.start_lives,
            g_Session->run.score_disabled);
    } else if (replay->file->stages[stage_number - 1] != nullptr) {
        // Stage n's previous slot is n - 1, so Phantasm (stage 8) writes
        // into its own slot, as the original does.
        replay->file->stages[stage_number - 1]->score =
            (int32_t)g_Session->score.value;
    }
    const int32_t slot = M_Slot();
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
    stage->graze_total = g_Session->player.graze_total;
    stage->bombs = (uint8_t)X87_Ftol(g_Session->player.bombs);
    stage->lives = (uint8_t)X87_Ftol(g_Session->player.lives);
    stage->power = (uint8_t)X87_Ftol(g_Session->player.power);
    stage->rank = (uint8_t)g_Session->rank.value;
    stage->point_items_total = g_Session->player.point_items_total;
    stage->rng_seed = g_Session->run.rng_seed;
    stage->power_item_combo = (uint8_t)g_Session->player.power_item_combo;
    stage->cherry = g_Session->cherry.value - g_Session->cherry.offset;
    stage->cherry_max = g_Session->cherry.max - g_Session->cherry.offset;
    stage->cherry_plus = g_Session->cherry.plus - g_Session->cherry.offset;
    stage->spell_cards = (uint8_t)g_Session->stats.spell_cards_captured;
    stage->point_extends = g_Session->player.extends;
    stage->next_extend_points = g_Session->player.next_extend_items;
    replay->cursor = 0;
    replay->fps_cursor = 0;
    stage->frames = M_Grow(
        stage->frames, &replay->capacities[slot], 1, sizeof(REPLAY_FRAME));
    stage->frames[0] = (REPLAY_FRAME) {};
    stage->frame_count = 1;
    replay->skip_record = g_Settings->fix_input_lag;
    return OK;
}

static CHAIN_STATUS M_Mark(void *const arg)
{
    M_REPLAY *const replay = arg;
    replay->events = 0;
    Random_ResetGenerated();
    if (m_PauseMarked) {
        replay->events |= REPLAY_EVENT_PAUSE;
    }
    m_PauseMarked = false;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Record(void *const arg)
{
    M_REPLAY *const replay = arg;
    if (replay->skip_record) {
        replay->skip_record = false;
        return CHAIN_CONTINUE;
    }
    if (!g_Session->run.playing || !M_IsReady(replay)) {
        return CHAIN_CONTINUE;
    }
    if (!g_Settings->fix_input_lag) {
        Buttons_TakeLive();
    }
    if (g_Session->run.score_disabled) {
        return CHAIN_CONTINUE;
    }
    const int32_t slot = M_Slot();
    REPLAY_FILE *const file = replay->file;
    REPLAY_STAGE *const stage = file->stages[slot];
    replay->cursor++;
    stage->frames = M_Grow(
        stage->frames, &replay->capacities[slot], replay->cursor + 1,
        sizeof(REPLAY_FRAME));
    stage->frames[replay->cursor] =
        (REPLAY_FRAME) { g_Buttons->word, replay->events };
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
    if (!g_Session->run.playing || g_Session->run.score_disabled
        || !M_IsReady(replay)) {
        return CHAIN_CONTINUE;
    }
    const int32_t slot = M_Slot();
    const REPLAY_FILE *const file = replay->file;
    const REPLAY_STAGE *const stage = file->stages[slot];
    if (replay->cursor < stage->frame_count) {
        const REPLAY_FRAME *const frame = &stage->frames[replay->cursor];
        Buttons_Play(frame->buttons);
        // VsyncPatch's original also reads the buttons while paused: take
        // the buttons held on resume as held the calc before.
        if (replay->early_events && (frame->events & REPLAY_EVENT_PAUSE) != 0) {
            Buttons_HoldPlay();
        }
        replay->cursor++;
    } else {
        // The original reads on into whatever follows the stage.
        if (!replay->past_end_logged) {
            LOG_WARNING("replay slot %d has no more frames", slot);
            replay->past_end_logged = true;
        }
        Buttons_Play(0);
    }
    // Each sample restores the byte after the current one, the rate 30
    // calcs later. Past the last byte the rate stays.
    if (replay->frame % M_FPS_FRAMES == 0) {
        if (replay->fps_cursor + 1 < file->fps_counts[slot]) {
            m_Playback.fps = file->fps[slot][replay->fps_cursor + 1] & 0x7f;
            m_Playback.fps_warning =
                (file->fps[slot][replay->fps_cursor + 1] & 0x80) != 0;
        }
        replay->fps_cursor++;
    }
    replay->frame++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Restart(void *const arg)
{
    const M_REPLAY *const replay = arg;
    if (!g_Session->run.playing || !M_IsReady(replay)) {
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

static CHAIN_STATUS M_Draw(void *const arg)
{
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    M_REPLAY *const replay = arg;
    Chain_Remove(&replay->draw);
    Chain_Remove(&replay->restart);
    Chain_Remove(&replay->mark);
    Replay_Free(replay->file);
    Mem_Free(replay->path);
    Mem_Free(replay);
    m_Replay = nullptr;
}

static int32_t M_ClearLowWord(const int32_t value)
{
    return (int32_t)((uint32_t)value & 0xffff0000u);
}

// Clears the buttons word of frame index of slot where the original finds
// it in the loaded file: past a slot's frames come the next present
// slot's header, then that slot's frames.
static void M_ClearButtons(REPLAY_FILE *const file, int32_t slot, int32_t index)
{
    REPLAY_STAGE *stage = file->stages[slot];
    while (index >= stage->frame_count) {
        index -= stage->frame_count;
        do {
            slot++;
        } while (slot < 8 && file->stages[slot] == nullptr);
        if (slot == 8) {
            LOG_WARNING("replay end of stage clears a frame rate byte");
            return;
        }
        stage = file->stages[slot];
        if (index < M_STAGE_HEADER_WORDS) {
            switch (index) {
            case 0:
                stage->score = M_ClearLowWord(stage->score);
                break;
            case 1:
                stage->point_items_total =
                    M_ClearLowWord(stage->point_items_total);
                break;
            case 2:
                stage->cherry = M_ClearLowWord(stage->cherry);
                break;
            case 3:
                stage->cherry_max = M_ClearLowWord(stage->cherry_max);
                break;
            case 4:
                stage->cherry_plus = M_ClearLowWord(stage->cherry_plus);
                break;
            case 5:
                stage->graze_total = M_ClearLowWord(stage->graze_total);
                break;
            case 6:
                stage->point_extends = M_ClearLowWord(stage->point_extends);
                break;
            case 7:
                stage->next_extend_points =
                    M_ClearLowWord(stage->next_extend_points);
                break;
            case 8:
                stage->rng_seed = 0;
                break;
            case 9:
                stage->bombs = 0;
                stage->rank = 0;
                break;
            default: // padding
                break;
            }
            return;
        }
        index -= M_STAGE_HEADER_WORDS;
    }
    stage->frames[index].buttons = 0;
}

// Returns whether file was recorded with the current config, which the
// original asks only outside practice, Extra and Phantasm.
static bool M_HasCurrentConfig(const REPLAY_FILE *const file)
{
    uint8_t config[M_CONFIG_SIZE];
    M_BuildConfig(config, (uint8_t)g_Settings->lives, g_Settings->slowdown);
    return g_Session->run.in_practice
        || g_Session->run.difficulty >= DIFFICULTY_EXTRA
        || memcmp(config, file->config, M_CONFIG_SIZE) == 0;
}

// Sets the score of the current slot and of the file, then writes file to
// path with new keys drawn from the gameplay RNG.
static RESULT M_WriteFile(REPLAY_FILE *const file, WRITER *const writer)
{
    file->stages[M_Slot()]->score = (int32_t)g_Session->score.value;
    file->score = g_Session->score.shown;
    file->random[0] = (uint8_t)(Random_U16InRange(128) + 64);
    file->random[1] = (uint8_t)Random_U16InRange(256);
    file->random[2] = (uint8_t)Random_U16InRange(256);
    return Replay_Write(writer, file);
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
    *out = (REPLAY_SUMMARY) {
        .shot = file->shot,
        .difficulty = file->difficulty,
        .score = file->score,
        .slowdown = file->slowdown,
    };
    const bool run_on = file->date[M_DATE_SIZE - 1] != '\0';
    snprintf(
        out->date, sizeof(out->date), "%s%s", file->date,
        run_on ? file->name : "");
    memcpy(out->name, file->name, sizeof(out->name));
    for (int32_t i = 1; i <= 7; i++) {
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
    for (int32_t i = 1; i <= 7; i++) {
        if (file->stages[i] != nullptr) {
            Mem_Free(file->stages[i]->frames);
            Mem_Free(file->stages[i]);
        }
        Mem_Free(file->fps[i]);
    }
    Mem_Free(file);
}

void Replay_TakeLiveButtons(void)
{
    if (g_Settings->fix_input_lag && !g_Session->run.in_replay) {
        Buttons_TakeLive();
    }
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
    replay->fix_desync = g_Settings->fix_replay_desync;
    replay->path = path != nullptr ? Mem_Dup(path, strlen(path) + 1) : nullptr;
    if (mode == REPLAY_RECORD) {
        Chain_InitElem(&replay->calc, M_Record, replay);
        replay->calc.added = M_RecordAdded;
        replay->calc.deleted = M_Deleted;
        MUST(Chain_AddCalc(&replay->calc, M_RECORD_PRIORITY));
        Chain_InitElem(&replay->mark, M_Mark, replay);
        MUST(Chain_AddCalc(&replay->mark, M_MARK_PRIORITY));
    } else {
        Chain_InitElem(&replay->calc, M_Play, replay);
        replay->calc.added = M_PlayAdded;
        replay->calc.deleted = M_Deleted;
        MUST(Chain_AddCalc(&replay->calc, M_PLAY_PRIORITY));
        Chain_InitElem(&replay->restart, M_Restart, replay);
        MUST(Chain_AddCalc(&replay->restart, M_RESTART_PRIORITY));
    }
    Chain_InitElem(&replay->draw, M_Draw, replay);
    return Chain_AddDraw(&replay->draw, M_DRAW_PRIORITY);
}

void Replay_EndStage(void)
{
    M_REPLAY *const replay = m_Replay;
    if (replay == nullptr || !M_IsReady(replay)) {
        return;
    }
    const int32_t slot = M_Slot();
    if (replay->mode == REPLAY_PLAY) {
        if (replay->fix_desync) {
            // A stage of the original with VsyncPatch rev4 ends on the calc
            // before its last frame, the original's a calc earlier.
            const REPLAY_STAGE *const stage = replay->file->stages[slot];
            if (stage->frame_count - replay->cursor == 1) {
                replay->early_events = true;
            }
            return;
        }
        // The original closes a played stage too, in the loaded file: one
        // that ran a calc long clears the low word of the next score.
        replay->cursor++;
        M_ClearButtons(replay->file, slot, replay->cursor);
        return;
    }
    REPLAY_STAGE *const stage = replay->file->stages[slot];
    replay->cursor++;
    stage->frames = M_Grow(
        stage->frames, &replay->capacities[slot], replay->cursor + 1,
        sizeof(REPLAY_FRAME));
    stage->frames[replay->cursor] = (REPLAY_FRAME) {};
    stage->frame_count = replay->cursor + 1;
}

void Replay_Discard(void)
{
    if (m_Replay != nullptr) {
        Chain_Remove(&m_Replay->calc);
    }
}

void Replay_MarkEvent(const REPLAY_EVENT event)
{
    if (m_Replay != nullptr && m_Replay->mode == REPLAY_RECORD) {
        m_Replay->events |= (uint16_t)event;
    }
}

void Replay_MarkPause(void)
{
    m_PauseMarked = true;
}

void Replay_Reset(void)
{
    memset(&m_Playback, 0, sizeof(m_Playback));
    m_Playback.fps = 60;
    m_PauseMarked = false;
}

void Replay_SetSpeed(const REPLAY_SPEED speed)
{
    m_Playback.speed = speed;
}

bool Replay_HasStage(const int32_t stage)
{
    ASSERT(stage >= STAGE_1 && stage <= STAGE_EXTRA);
    const M_REPLAY *const replay = m_Replay;
    return replay != nullptr && replay->mode == REPLAY_PLAY
        && replay->file != nullptr && replay->file->stages[stage] != nullptr;
}

RESULT Replay_ResaveIfScoreChanged(WRITER *const writer)
{
    M_REPLAY *const replay = m_Replay;
    if (replay != nullptr && replay->fix_desync) {
        Chain_Remove(&replay->calc);
        return OK;
    }
    if (replay == nullptr || g_Session->score.value == replay->file->score) {
        return OK;
    }
    RESULT result = OK;
    if (M_HasCurrentConfig(replay->file)) {
        result = M_WriteFile(replay->file, writer);
    }
    Chain_Remove(&replay->calc);
    return result;
}

RESULT Replay_Save(WRITER *const writer, const REPLAY_SAVE_INFO *const info)
{
    M_REPLAY *const replay = m_Replay;
    if (replay == nullptr) {
        return OK;
    }
    REPLAY_FILE *const file = replay->file;
    RESULT result = OK;
    if (replay->mode == REPLAY_RECORD && M_IsReady(replay)
        && M_HasCurrentConfig(file) && file->config[M_CONFIG_SLOWDOWN] == 0) {
        Replay_EndStage();
        file->slowdown = info->slowdown;
        snprintf(file->name, sizeof(file->name), "%s", info->name);
        memcpy(file->date, info->date, M_DATE_SIZE);
        file->date[M_DATE_SIZE] = '\0';
        result = M_WriteFile(file, writer);
    }
    Chain_Remove(&replay->calc);
    return result;
}
