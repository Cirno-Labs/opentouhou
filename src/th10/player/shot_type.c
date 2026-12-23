#include "th10/player/shot_type.h"

#include "th10/player/shots.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/math/common.h"
#include "core/vfs.h"

#include <math.h>
#include <string.h>

#define M_OPTIONS_OFFSET 0x20
#define M_OPTION_ROW_SIZE 12
#define M_LISTS_OFFSET 0x110
#define M_LIST_SIZE 8
#define M_SHOT_SIZE 0x34
#define M_LIST_COUNT (SHOT_LEVEL_COUNT * 2)
#define M_OPTION_COUNT 4
#define M_POWER_PER_LEVEL 20

// Resolve the callback numbers of the shots. Number 0 is no callback in
// each table.
static const SHOT_ON_FIRE m_OnFire[] = {
    nullptr,
    Player_TargetBullet,
};

static const SHOT_ON_UPDATE m_OnUpdate[] = {
    nullptr,
    Player_SteerHomingBullet,
    Player_PinLaserToOption,
};

// Holds the numbers of the third callback, which nothing calls, and of
// the hit callbacks: each number names no callback.
static const SHOT_ON_HIT m_OnHit[] = {
    nullptr,
};

static RESULT M_CountShots(
    READER *const reader, const uint32_t offset, int32_t *const count)
{
    FAIL_IF(
        offset >= Reader_Size(reader), "list at 0x%x is outside the file",
        offset);
    Reader_Seek(reader, offset);
    *count = 0;
    while (Reader_ReadI8(reader) >= 0 && !Reader_Failed(reader)) {
        Reader_Skip(reader, M_SHOT_SIZE - 1);
        (*count)++;
    }
    FAIL_IF(Reader_Failed(reader), "list at 0x%x has no closing shot", offset);
    return OK;
}

static RESULT M_ReadShot(READER *const reader, SHOT *const shot)
{
    shot->period = Reader_ReadI8(reader);
    shot->phase = Reader_ReadI8(reader);
    shot->damage = Reader_ReadI16(reader);
    shot->offset_x = Reader_ReadF32(reader);
    shot->offset_y = Reader_ReadF32(reader);
    shot->width = Reader_ReadF32(reader);
    shot->height = Reader_ReadF32(reader);
    shot->angle = Reader_ReadF32(reader);
    shot->speed = Reader_ReadF32(reader);
    const int8_t option = Reader_ReadI8(reader);
    const uint8_t kind = Reader_ReadU8(reader);
    shot->script = Reader_ReadI16(reader);
    shot->hit_script = Reader_ReadI16(reader);
    shot->sound = Reader_ReadI16(reader);
    const uint32_t on_fire = Reader_ReadU32(reader);
    const uint32_t on_update = Reader_ReadU32(reader);
    const uint32_t extra = Reader_ReadU32(reader);
    const uint32_t on_hit = Reader_ReadU32(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(shot->period == 0, "shot period is 0");
    FAIL_IF(
        option < 0 || option > M_OPTION_COUNT, "shot option %d is unknown",
        option);
    FAIL_IF(
        kind != SHOT_KIND_PLAIN && kind != SHOT_KIND_SPLASH
            && kind != SHOT_KIND_LASER,
        "shot kind %u is unknown", kind);
    FAIL_IF(
        on_fire >= ARRAY_SIZE(m_OnFire), "fire callback %u is unknown",
        on_fire);
    FAIL_IF(
        on_update >= ARRAY_SIZE(m_OnUpdate), "update callback %u is unknown",
        on_update);
    FAIL_IF(
        m_OnUpdate[on_update] == Player_PinLaserToOption && option == 0,
        "shot of the player follows an option");
    FAIL_IF(extra >= ARRAY_SIZE(m_OnHit), "callback %u is unknown", extra);
    FAIL_IF(
        on_hit >= ARRAY_SIZE(m_OnHit), "hit callback %u is unknown", on_hit);
    shot->option = (uint8_t)option;
    shot->kind = (SHOT_KIND)kind;
    shot->on_fire = m_OnFire[on_fire];
    shot->on_update = m_OnUpdate[on_update];
    shot->on_hit = m_OnHit[on_hit];
    return OK;
}

static RESULT M_ReadList(
    READER *const reader, const uint32_t offset, SHOT_LIST *const list)
{
    MUST(M_CountShots(reader, offset, &list->count));
    list->shots = Mem_AllocArrZ((size_t)list->count, sizeof(SHOT));
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < list->count; i++) {
        MUST(M_ReadShot(reader, &list->shots[i]), "shot %d", i);
    }
    return OK;
}

static void M_ReadOptionPlaces(
    READER *const reader, SHOT_OPTION_PLACE *const places)
{
    for (int32_t i = 0; i < SHOT_OPTION_ROW_COUNT; i++) {
        places[i].x = Reader_ReadF32(reader);
        places[i].y = Reader_ReadF32(reader);
        Reader_Skip(reader, M_OPTION_ROW_SIZE - 8);
    }
}

static SHOT_LIST *M_GetList(SHOT_TYPE *const out, const int32_t index)
{
    return index < SHOT_LEVEL_COUNT
        ? &out->lists[index]
        : &out->lists_focused[index - SHOT_LEVEL_COUNT];
}

static RESULT M_Read(READER *const reader, SHOT_TYPE *const out)
{
    Reader_Skip(reader, 2);
    const uint16_t list_count = Reader_ReadU16(reader);
    Reader_Seek(reader, 0x10);
    out->speed = Reader_ReadF32(reader);
    out->speed_focused = Reader_ReadF32(reader);
    Reader_Seek(reader, M_OPTIONS_OFFSET);
    M_ReadOptionPlaces(reader, out->options);
    M_ReadOptionPlaces(reader, out->options_focused);
    MUST(Reader_Result(reader));
    FAIL_IF(list_count != M_LIST_COUNT, "%u lists, not 10", list_count);
    const float diagonal = (float)sin(MATH_QUARTER_PI);
    out->speed_diagonal = diagonal * out->speed;
    out->speed_diagonal_focused = diagonal * out->speed_focused;
    for (int32_t i = 0; i < M_LIST_COUNT; i++) {
        Reader_Seek(reader, M_LISTS_OFFSET + (size_t)i * M_LIST_SIZE);
        const uint32_t offset = Reader_ReadU32(reader);
        MUST(Reader_Result(reader), "list %d", i);
        MUST(M_ReadList(reader, offset, M_GetList(out, i)), "list %d", i);
    }
    return OK;
}

RESULT Player_ReadShotType(READER *const reader, SHOT_TYPE *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Read(reader, out);
    if (!IS_OK(result)) {
        Player_FreeShotType(out);
    }
    return result;
}

RESULT Player_LoadShotType(const char *const path, SHOT_TYPE *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    MUST(
        Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader),
        "the shot type cannot be read");
    const RESULT result = Player_ReadShotType(&reader, out);
    Reader_Close(&reader);
    return Result_Prefix(result, "%s", path);
}

void Player_FreeShotType(SHOT_TYPE *const shot_type)
{
    for (int32_t i = 0; i < M_LIST_COUNT; i++) {
        Mem_Free(M_GetList(shot_type, i)->shots);
    }
    memset(shot_type, 0, sizeof(*shot_type));
}

const SHOT_LIST *Player_GetShotList(
    const SHOT_TYPE *const shot_type, const int32_t power, const bool focused)
{
    int32_t level = power / M_POWER_PER_LEVEL;
    if (level >= SHOT_LEVEL_COUNT) {
        level = SHOT_LEVEL_COUNT - 1;
    }
    return focused //
        ? &shot_type->lists_focused[level]
        : &shot_type->lists[level];
}
