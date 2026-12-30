#include "th11/player/shot_type.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/vfs.h"

#include <limits.h>
#include <string.h>

#define M_LISTS_OFFSET 0x268
#define M_LIST_SIZE 8
#define M_SHOT_SIZE 0x34
#define M_OPTION_COUNT 8
#define M_CALLBACK_COUNT 5

static RESULT M_CountShots(
    READER *const reader, const uint32_t offset, int32_t *const count)
{
    Reader_Seek(reader, offset);
    *count = 0;
    while (Reader_ReadI8(reader) >= 0 && !Reader_Failed(reader)) {
        FAIL_IF(*count == INT32_MAX, "shot list is too large");
        Reader_Skip(reader, M_SHOT_SIZE - 1);
        (*count)++;
    }
    MUST(Reader_Result(reader), "shot list has no terminator");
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
    shot->option = Reader_ReadI8(reader);
    shot->kind = Reader_ReadU8(reader);
    shot->script = Reader_ReadI16(reader);
    shot->hit_script = Reader_ReadI16(reader);
    shot->sound = Reader_ReadI16(reader);
    shot->on_fire = Reader_ReadU32(reader);
    shot->on_update = Reader_ReadU32(reader);
    shot->other_callback = Reader_ReadU32(reader);
    shot->on_hit = Reader_ReadU32(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(shot->period == 0, "shot period is 0");
    FAIL_IF(
        shot->option < 0 || shot->option > M_OPTION_COUNT,
        "shot option %d is unknown", shot->option);
    FAIL_IF(
        shot->on_fire >= M_CALLBACK_COUNT, "fire callback %u is unknown",
        shot->on_fire);
    FAIL_IF(
        shot->on_update >= M_CALLBACK_COUNT, "update callback %u is unknown",
        shot->on_update);
    FAIL_IF(
        shot->other_callback != 0, "callback %u is unknown",
        shot->other_callback);
    FAIL_IF(shot->on_hit != 0, "hit callback %u is unknown", shot->on_hit);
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

static RESULT M_Read(READER *const reader, SHOT_TYPE *const out)
{
    Reader_Seek(reader, 2);
    out->list_count = Reader_ReadU16(reader);
    out->hit_width = Reader_ReadF32(reader);
    out->graze_width = Reader_ReadF32(reader);
    out->item_width = Reader_ReadF32(reader);
    out->speed = Reader_ReadF32(reader);
    out->speed_focused = Reader_ReadF32(reader);
    out->speed_diagonal = Reader_ReadF32(reader);
    out->speed_diagonal_focused = Reader_ReadF32(reader);
    out->power_levels = Reader_ReadI32(reader);
    out->power_unit = Reader_ReadI32(reader);
    for (int32_t i = 0; i < SHOT_OPTION_PLACE_COUNT; i++) {
        out->options[i].x = Reader_ReadF32(reader);
        out->options[i].y = Reader_ReadF32(reader);
    }
    MUST(Reader_Result(reader));
    FAIL_IF(out->list_count == 0, "shot type has no lists");
    FAIL_IF(
        out->power_levels < 0 || out->power_levels > M_OPTION_COUNT,
        "power level %d is unknown", out->power_levels);
    FAIL_IF(out->power_unit <= 0, "power unit %d is invalid", out->power_unit);
    FAIL_IF(
        out->power_levels > INT32_MAX / out->power_unit,
        "maximum power is too large");
    const size_t lists_end =
        M_LISTS_OFFSET + (size_t)out->list_count * M_LIST_SIZE;
    FAIL_IF(lists_end > Reader_Size(reader), "shot directory is truncated");
    out->lists = Mem_AllocArrZ((size_t)out->list_count, sizeof(SHOT_LIST));
    for (int32_t i = 0; i < out->list_count; i++) {
        Reader_Seek(reader, M_LISTS_OFFSET + (size_t)i * M_LIST_SIZE);
        const uint32_t offset = Reader_ReadU32(reader);
        MUST(Reader_Result(reader), "list %d", i);
        FAIL_IF(
            offset < lists_end || offset >= Reader_Size(reader),
            "list %d at 0x%x is outside shot data", i, offset);
        MUST(M_ReadList(reader, offset, &out->lists[i]), "list %d", i);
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
    if (shot_type->lists != nullptr) {
        for (int32_t i = 0; i < shot_type->list_count; i++) {
            Mem_Free(shot_type->lists[i].shots);
        }
        Mem_Free(shot_type->lists);
    }
    memset(shot_type, 0, sizeof(*shot_type));
}
