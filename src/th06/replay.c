#include "th06/replay.h"

#include "th06/buttons.h"
#include "th06/gui.h"
#include "th06/session.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <limits.h>
#include <string.h>

#define M_HEADER_SIZE 0x50
#define M_STAGE_HEADER_SIZE 16
#define M_FRAME_SIZE 8
#define M_END_FRAME 9999999
#define M_CHECKSUM_START 0x3f000318u

#define M_END_FRAME 9999999

typedef struct {
    REPLAY_FILE *file;
    REPLAY_MODE mode;
    char *path;
    int32_t frame;
    int32_t cursor;
    int32_t capacities[8];
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    CHAIN_ELEM restart;
} M_REPLAY;

static M_REPLAY *m_Replay;

static RESULT M_ReadStage(READER *const reader, REPLAY_STAGE *const stage)
{
    FAIL_IF(
        Reader_Remaining(reader) < M_STAGE_HEADER_SIZE + 2 * M_FRAME_SIZE,
        "replay stage is too short");
    FAIL_IF(
        (Reader_Remaining(reader) - M_STAGE_HEADER_SIZE) % M_FRAME_SIZE != 0,
        "replay stage has a partial frame");
    stage->score = Reader_ReadI32(reader);
    FAIL_IF(
        stage->score < 0 || stage->score >= 1900000000,
        "replay stage score exceeds the extend range");
    stage->rng_seed = Reader_ReadU16(reader);
    stage->point_items_total = Reader_ReadU16(reader);
    stage->power = Reader_ReadU8(reader);
    stage->lives = Reader_ReadU8(reader);
    stage->bombs = Reader_ReadU8(reader);
    FAIL_IF(
        stage->lives > 8 || stage->bombs > 8,
        "replay stage lives or bombs exceed eight");
    stage->rank = Reader_ReadU8(reader);
    stage->power_item_combo = Reader_ReadU8(reader);
    Reader_Skip(reader, 3);
    stage->frame_count = (int32_t)(Reader_Remaining(reader) / M_FRAME_SIZE);
    stage->frames =
        Mem_AllocArr((size_t)stage->frame_count, sizeof(REPLAY_FRAME));
    bool ended = false;
    int32_t previous = 0;
    for (int32_t i = 0; i < stage->frame_count; i++) {
        REPLAY_FRAME *const frame = &stage->frames[i];
        frame->frame = Reader_ReadI32(reader);
        frame->buttons = Reader_ReadU16(reader);
        Reader_Skip(reader, 2);
        if (!ended) {
            FAIL_IF(
                frame->frame < previous || frame->frame > M_END_FRAME,
                "replay frames are out of order");
            previous = frame->frame;
            if (frame->frame == M_END_FRAME) {
                FAIL_IF(i == 0, "replay stage starts at its end marker");
                ended = true;
            }
        }
    }
    FAIL_IF(!ended, "replay stage has no end marker");
    FAIL_IF(
        stage->frames[stage->frame_count - 1].frame != M_END_FRAME,
        "replay stage does not end with its end marker");
    return Reader_Result(reader);
}

static RESULT M_Read(READER *const reader, REPLAY_FILE *const file)
{
    char magic[4];
    Reader_ReadBytes(reader, magic, sizeof(magic));
    FAIL_IF(memcmp(magic, "T6RP", sizeof(magic)) != 0, "invalid replay magic");
    const uint16_t version = Reader_ReadU16(reader);
    FAIL_IF(version != 0x102, "unsupported replay version 0x%x", version);
    file->shot = Reader_ReadU8(reader);
    file->difficulty = Reader_ReadU8(reader);
    FAIL_IF(file->shot > 3, "invalid replay shot %u", file->shot);
    FAIL_IF(
        file->difficulty > DIFFICULTY_EXTRA, "invalid replay difficulty %u",
        file->difficulty);
    Reader_Skip(reader, 4);
    file->random[2] = Reader_ReadU8(reader);
    file->random[3] = Reader_ReadU8(reader);
    file->random[0] = Reader_ReadU8(reader);
    file->random[1] = Reader_ReadU8(reader);
    Reader_ReadBytes(reader, file->date, 8);
    file->date[8] = '\0';
    for (int32_t i = 0; i < 8; i++) {
        FAIL_IF((uint8_t)file->date[i] > 0x7f, "replay date is not ASCII");
    }
    Reader_Skip(reader, 1);
    char name_bytes[9];
    Reader_ReadBytes(reader, name_bytes, sizeof(name_bytes));
    size_t name_size = 0;
    while (name_size < 8 && name_bytes[name_size] != '\0') {
        name_size++;
    }
    char *name;
    MUST(Cp932_Decode(name_bytes, name_size, &name), "replay name");
    memcpy(file->name, name, strlen(name) + 1);
    Mem_Free(name);
    Reader_Skip(reader, 2);
    file->score = Reader_ReadU32(reader);
    Reader_Skip(reader, 4);
    file->slowdown = Reader_ReadF32(reader);
    Reader_Skip(reader, 4);
    uint32_t offsets[8] = {};
    for (int32_t i = 1; i <= 7; i++) {
        offsets[i] = Reader_ReadU32(reader);
        FAIL_IF(
            offsets[i] != 0
                && (offsets[i] < M_HEADER_SIZE
                    || offsets[i] >= Reader_Size(reader)),
            "replay stage %d is outside the file", i);
    }
    MUST(Reader_Result(reader));
    bool any_stage = false;
    for (int32_t i = 1; i <= 7; i++) {
        if (offsets[i] == 0) {
            continue;
        }
        any_stage = true;
        size_t end = Reader_Size(reader);
        for (int32_t j = 1; j <= 7; j++) {
            if (offsets[j] > offsets[i] && offsets[j] < end) {
                end = offsets[j];
            }
        }
        Reader_Seek(reader, offsets[i]);
        READER stage_reader = Reader_Slice(reader, end - offsets[i]);
        file->stages[i] = Mem_AllocZ(sizeof(REPLAY_STAGE));
        MUST(M_ReadStage(&stage_reader, file->stages[i]), "replay stage %d", i);
    }
    FAIL_IF(!any_stage, "replay has no stages");
    return OK;
}

static RESULT M_Validate(uint8_t *const bytes, const size_t size)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    Reader_Seek(&reader, 8);
    const uint32_t expected = Reader_ReadU32(&reader);
    Reader_Skip(&reader, 2);
    uint8_t key = Reader_ReadU8(&reader);
    for (size_t i = 0xf; i < size; i++) {
        bytes[i] = (uint8_t)(bytes[i] - key);
        key = (uint8_t)(key + 7);
    }
    uint32_t checksum = M_CHECKSUM_START;
    for (size_t i = 0xe; i < size; i++) {
        checksum += bytes[i];
    }
    FAIL_IF(checksum != expected, "replay checksum does not match");
    return OK;
}

static void M_WriteStage(WRITER *const writer, const REPLAY_STAGE *const stage)
{
    Writer_WriteI32(writer, stage->score);
    Writer_WriteU16(writer, stage->rng_seed);
    Writer_WriteU16(writer, stage->point_items_total);
    Writer_WriteU8(writer, stage->power);
    Writer_WriteU8(writer, stage->lives);
    Writer_WriteU8(writer, stage->bombs);
    Writer_WriteU8(writer, stage->rank);
    Writer_WriteU8(writer, stage->power_item_combo);
    Writer_WriteU8(writer, 0);
    Writer_WriteU16(writer, 0);
    for (int32_t i = 0; i < stage->frame_count; i++) {
        Writer_WriteI32(writer, stage->frames[i].frame);
        Writer_WriteU16(writer, stage->frames[i].buttons);
        Writer_WriteU16(writer, 0);
    }
}

static RESULT M_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    const uint8_t *const random = file->random;
    char *name;
    MUST(Cp932_Encode(file->name, strlen(file->name), &name), "replay name");
    const size_t name_size = strlen(name);
    if (name_size > 8) {
        Mem_Free(name);
        return FAIL("replay name exceeds eight CP932 bytes");
    }
    uint8_t name_bytes[9] = {};
    memcpy(name_bytes, name, name_size);
    Mem_Free(name);
    uint32_t offsets[8] = {};
    size_t offset = M_HEADER_SIZE;
    for (int32_t i = 1; i <= 7; i++) {
        if (file->stages[i] != nullptr) {
            FAIL_IF(
                file->stages[i]->frame_count < 0
                    || file->stages[i]->frame_count
                        > (INT32_MAX - M_STAGE_HEADER_SIZE) / M_FRAME_SIZE,
                "replay frame count exceeds its size range");
            const size_t stage_size = M_STAGE_HEADER_SIZE
                + (size_t)file->stages[i]->frame_count * M_FRAME_SIZE;
            FAIL_IF(
                offset > UINT32_MAX || stage_size > UINT32_MAX - offset,
                "replay exceeds its offset range");
            offsets[i] = (uint32_t)offset;
            offset += stage_size;
        }
    }
    Writer_WriteBytes(writer, "T6RP", 4);
    Writer_WriteU16(writer, 0x102);
    Writer_WriteU8(writer, file->shot);
    Writer_WriteU8(writer, file->difficulty);
    Writer_WriteU32(writer, 0);
    Writer_WriteU8(writer, random[2]);
    Writer_WriteU8(writer, random[3]);
    Writer_WriteU8(writer, random[0]);
    Writer_WriteU8(writer, random[1]);
    Writer_WriteBytes(writer, file->date, 8);
    Writer_WriteU8(writer, 0);
    Writer_WriteBytes(writer, name_bytes, sizeof(name_bytes));
    Writer_WriteU16(writer, 0);
    Writer_WriteU32(writer, file->score);
    Writer_WriteF32(writer, file->slowdown + 1.12f);
    Writer_WriteF32(writer, file->slowdown);
    Writer_WriteF32(writer, file->slowdown + 2.34f);
    for (int32_t i = 1; i <= 7; i++) {
        Writer_WriteU32(writer, offsets[i]);
    }
    for (int32_t i = 1; i <= 7; i++) {
        if (file->stages[i] != nullptr) {
            M_WriteStage(writer, file->stages[i]);
        }
    }
    return OK;
}

static REPLAY_STAGE *M_Stage(const M_REPLAY *const replay)
{
    const int32_t stage = g_Session->run.stage;
    ASSERT(stage >= STAGE_1 && stage <= STAGE_EXTRA);
    return replay->file->stages[stage];
}

static bool M_IsReady(const M_REPLAY *const replay)
{
    return replay->file != nullptr && g_Session->run.stage >= STAGE_1
        && g_Session->run.stage <= STAGE_EXTRA && M_Stage(replay) != nullptr;
}

static void M_EnsureFrames(M_REPLAY *const replay, const int32_t count)
{
    const int32_t index = g_Session->run.stage;
    int32_t *const capacity = &replay->capacities[index];
    if (*capacity >= count) {
        return;
    }
    *capacity = count <= INT32_MAX / 2 ? count * 2 : count;
    REPLAY_STAGE *const stage = M_Stage(replay);
    stage->frames =
        Mem_ReallocArr(stage->frames, (size_t)*capacity, sizeof(REPLAY_FRAME));
}

static RESULT M_Load(M_REPLAY *const replay)
{
    size_t size;
    const uint8_t *const data = ReplayFiles_Find(replay->path, &size);
    FAIL_IF(data == nullptr, "no replay is kept for %s", replay->path);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    MUST(Replay_Load(&reader, &replay->file), "%s", replay->path);
    for (int32_t i = 1; i <= 7; i++) {
        if (replay->file->stages[i] != nullptr) {
            replay->capacities[i] = replay->file->stages[i]->frame_count;
        }
    }
    return OK;
}

static RESULT M_PlayAdded(void *const arg)
{
    M_REPLAY *const replay = arg;
    replay->frame = 0;
    if (replay->file == nullptr) {
        MUST(M_Load(replay));
    }
    const int32_t index = g_Session->run.stage;
    FAIL_IF(index < 1 || index > 7, "no replay stage %d", index);
    REPLAY_STAGE *const stage = replay->file->stages[index];
    FAIL_IF(stage == nullptr, "replay has no stage %d", index);
    SESSION session = *g_Session;
    session.run.character = replay->file->shot / 2;
    session.run.shot_type = replay->file->shot % 2;
    session.run.difficulty = replay->file->difficulty;
    session.player.point_items_total = stage->point_items_total;
    Random_Seed(stage->rng_seed);
    session.rank.value = stage->rank;
    session.player.lives = (int8_t)stage->lives;
    session.player.bombs = (int8_t)stage->bombs;
    session.player.power = stage->power;
    replay->cursor = 0;
    session.player.power_item_combo = (int8_t)stage->power_item_combo;
    if (index >= 2 && replay->file->stages[index - 1] != nullptr) {
        session.score.shown = (uint32_t)replay->file->stages[index - 1]->score;
        session.score.value = session.score.shown;
    }
    Session_Restore(&session);
    return OK;
}

static RESULT M_RecordAdded(void *const arg)
{
    M_REPLAY *const replay = arg;
    replay->frame = 0;
    const int32_t index = g_Session->run.stage;
    FAIL_IF(index < 1 || index > 7, "no replay stage %d", index);
    if (replay->file == nullptr) {
        replay->file = Mem_AllocZ(sizeof(REPLAY_FILE));
        replay->file->shot =
            g_Session->run.character * 2 + g_Session->run.shot_type;
        replay->file->difficulty = (uint8_t)g_Session->run.difficulty;
        memcpy(replay->file->name, "NO N", 4);
    } else {
        REPLAY_STAGE *const previous = replay->file->stages[index - 1];
        FAIL_IF(previous == nullptr, "replay has no previous stage");
        previous->score = (int32_t)g_Session->score.value;
    }
    if (replay->file->stages[index] != nullptr) {
        Mem_Free(replay->file->stages[index]->frames);
        Mem_Free(replay->file->stages[index]);
        replay->capacities[index] = 0;
    }
    REPLAY_STAGE *const stage = Mem_AllocZ(sizeof(REPLAY_STAGE));
    replay->file->stages[index] = stage;
    stage->bombs = (uint8_t)g_Session->player.bombs;
    stage->lives = (uint8_t)g_Session->player.lives;
    stage->power = (uint8_t)g_Session->player.power;
    stage->rank = (uint8_t)g_Session->rank.value;
    stage->point_items_total = g_Session->player.point_items_total;
    stage->rng_seed = g_Session->run.rng_seed;
    stage->power_item_combo = (uint8_t)g_Session->player.power_item_combo;
    replay->cursor = 0;
    M_EnsureFrames(replay, 1);
    stage->frames[0] = (REPLAY_FRAME) {};
    stage->frame_count = 1;
    return OK;
}

static CHAIN_STATUS M_Record(void *const arg)
{
    M_REPLAY *const replay = arg;
    if (!g_Session->run.playing || !M_IsReady(replay)) {
        return CHAIN_CONTINUE;
    }
    REPLAY_STAGE *const stage = M_Stage(replay);
    const uint16_t buttons = g_Buttons->word & BUTTONS_MASK_recorded;
    if (buttons != stage->frames[replay->cursor].buttons) {
        replay->cursor++;
        M_EnsureFrames(replay, replay->cursor + 1);
        stage->frames[replay->cursor] =
            (REPLAY_FRAME) { replay->frame, buttons };
        stage->frame_count = replay->cursor + 1;
    }
    replay->frame++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Play(void *const arg)
{
    M_REPLAY *const replay = arg;
    if (!g_Session->run.playing || !M_IsReady(replay)) {
        return CHAIN_CONTINUE;
    }
    const REPLAY_STAGE *const stage = M_Stage(replay);
    while (replay->cursor + 1 < stage->frame_count
           && replay->frame >= stage->frames[replay->cursor + 1].frame) {
        replay->cursor++;
    }
    Buttons_Play(stage->frames[replay->cursor].buttons);
    replay->frame++;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Restart(void *const arg)
{
    const M_REPLAY *const replay = arg;
    return M_IsReady(replay) && g_Session->run.playing && Gui_IsMsgRunning()
            && Gui_IsMsgSkippable() && replay->frame % 3 != 2
        ? CHAIN_RESTART
        : CHAIN_CONTINUE;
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
    Replay_Free(replay->file);
    Mem_Free(replay->path);
    Mem_Free(replay);
    m_Replay = nullptr;
}

RESULT Replay_Load(READER *const reader, REPLAY_FILE **const out)
{
    *out = nullptr;
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(size < M_HEADER_SIZE, "replay header is too short");
    FAIL_IF(size > INT32_MAX, "replay exceeds its size range");
    uint8_t *const bytes = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    MUST(Reader_Result(reader));
    RESULT result = M_Validate(bytes, size);
    REPLAY_FILE *file = nullptr;
    if (IS_OK(result)) {
        file = Mem_AllocZ(sizeof(REPLAY_FILE));
        READER decoded;
        Reader_OpenBuffer(&decoded, bytes, size, Reader_GetName(reader));
        result = M_Read(&decoded, file);
        Reader_Close(&decoded);
    }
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
    memcpy(out->date, file->date, sizeof(out->date));
    memcpy(out->name, file->name, sizeof(out->name));
    bool first = true;
    for (int32_t i = 1; i <= 7; i++) {
        const REPLAY_STAGE *const stage = file->stages[i];
        if (stage == nullptr) {
            continue;
        }
        out->stages[i] = true;
        out->stage_scores[i] = stage->score;
        if (first) {
            out->lives = stage->lives;
            out->bombs = stage->bombs;
            first = false;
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
    }
    Mem_Free(file);
}

RESULT Replay_Prepare(
    const REPLAY_SAVE_INFO *const info, REPLAY_FILE *const file)
{
    FAIL_IF(
        info == nullptr || info->name == nullptr || info->date == nullptr,
        "replay name or date is missing");
    FAIL_IF(strlen(info->date) != 8, "replay date must have eight bytes");
    for (int32_t i = 0; i < 8; i++) {
        FAIL_IF((uint8_t)info->date[i] > 0x7f, "replay date is not ASCII");
    }
    const size_t utf8_size = strlen(info->name);
    FAIL_IF(
        utf8_size >= sizeof(file->name),
        "replay name exceeds eight CP932 bytes");
    char *name;
    MUST(Cp932_Encode(info->name, utf8_size, &name), "replay name");
    const size_t name_size = strlen(name);
    Mem_Free(name);
    FAIL_IF(name_size > 8, "replay name exceeds eight CP932 bytes");
    memcpy(file->name, info->name, utf8_size + 1);
    memcpy(file->date, info->date, sizeof(file->date));
    float ratio = (info->achieved_frames / info->expected_frames - 0.5f) * 2.0f;
    if (ratio < 0.0f) {
        ratio = 0.0f;
    } else if (ratio >= 1.0f) {
        ratio = 1.0f;
    }
    file->slowdown = (1.0f - ratio) * 100.0f;
    return OK;
}

RESULT Replay_Write(WRITER *const writer, const REPLAY_FILE *const file)
{
    WRITER buffer;
    Writer_OpenBuffer(&buffer, &g_HeapAllocator, nullptr);
    RESULT result = M_Write(&buffer, file);
    if (!IS_OK(result)) {
        Result_Ignore(Writer_Close(&buffer));
        return result;
    }
    const size_t size = Writer_Tell(&buffer);
    uint32_t checksum = M_CHECKSUM_START;
    for (size_t i = 0xe; i < size; i++) {
        checksum += buffer.data[i];
    }
    Writer_Seek(&buffer, 8);
    Writer_WriteU32(&buffer, checksum);
    size_t buffer_size;
    uint8_t *const bytes = Writer_TakeBuffer(&buffer, &buffer_size);
    Result_Ignore(Writer_Close(&buffer));
    uint8_t key = file->random[0];
    for (size_t i = 0xf; i < size; i++) {
        bytes[i] = (uint8_t)(bytes[i] + key);
        key = (uint8_t)(key + 7);
    }
    Writer_WriteBytes(writer, bytes, buffer_size);
    Mem_Free(bytes);
    return Writer_Result(writer);
}

RESULT Replay_Register(const REPLAY_MODE mode, const char *const path)
{
    FAIL_IF(
        mode != REPLAY_RECORD && mode != REPLAY_PLAY, "unknown replay mode %d",
        mode);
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
    Chain_InitElem(
        &replay->calc, mode == REPLAY_RECORD ? M_Record : M_Play, replay);
    replay->calc.added = mode == REPLAY_RECORD ? M_RecordAdded : M_PlayAdded;
    replay->calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&replay->calc, mode == REPLAY_RECORD ? 15 : 5));
    if (mode == REPLAY_PLAY) {
        Chain_InitElem(&replay->restart, M_Restart, replay);
        MUST(Chain_AddCalc(&replay->restart, 16));
    }
    Chain_InitElem(&replay->draw, M_Draw, replay);
    return Chain_AddDraw(&replay->draw, 13);
}

void Replay_EndStage(void)
{
    M_REPLAY *const replay = m_Replay;
    if (replay == nullptr || replay->file == nullptr
        || g_Session->run.stage < STAGE_1 || g_Session->run.stage > STAGE_EXTRA
        || M_Stage(replay) == nullptr) {
        return;
    }
    REPLAY_STAGE *const stage = M_Stage(replay);
    M_EnsureFrames(replay, replay->cursor + 3);
    stage->frames[++replay->cursor] = (REPLAY_FRAME) { replay->frame, 0 };
    stage->frames[++replay->cursor] = (REPLAY_FRAME) { M_END_FRAME, 0 };
    stage->frame_count = replay->cursor + 1;
}

RESULT Replay_Save(WRITER *const writer, const REPLAY_SAVE_INFO *const info)
{
    M_REPLAY *const replay = m_Replay;
    if (replay == nullptr) {
        return OK;
    }
    RESULT result = OK;
    if (replay->mode == REPLAY_RECORD) {
        FAIL_IF(
            writer == nullptr || info == nullptr,
            "replay save information is missing");
        FAIL_IF(
            g_Session->run.stage < STAGE_1
                || g_Session->run.stage > STAGE_EXTRA,
            "no replay stage %d", g_Session->run.stage);
        FAIL_IF(
            replay->file == nullptr || M_Stage(replay) == nullptr,
            "replay has no stage to save");
        MUST(Replay_Prepare(info, replay->file));
        replay->file->score = g_Session->score.shown;
        Replay_EndStage();
        M_Stage(replay)->score = (int32_t)g_Session->score.value;
        uint8_t *const random = replay->file->random;
        random[0] = (uint8_t)(Random_U16InRange(128) + 64);
        random[1] = (uint8_t)Random_U16InRange(256);
        random[2] = (uint8_t)Random_U16InRange(256);
        random[3] = (uint8_t)Random_U16InRange(256);
        result = Replay_Write(writer, replay->file);
    }
    Replay_Discard();
    return result;
}

void Replay_Discard(void)
{
    if (m_Replay != nullptr) {
        Chain_Remove(&m_Replay->calc);
    }
}
