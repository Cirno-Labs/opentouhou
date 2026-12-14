#include "th09/player/shot_type.h"

#include "th09/player/character.h"
#include "th09/player/shots.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/math/common.h"
#include "core/vfs.h"

#include <math.h>

#define M_HEADER_SIZE 0x42c
#define M_TABLE_SIZE 8
#define M_SHOT_SIZE 0x38

static RESULT M_ReadShot(
    READER *const reader, const SHOT_CALLBACKS *const callbacks,
    SHOT *const shot)
{
    shot->frame = Reader_ReadI16(reader);
    Reader_Skip(reader, 2);
    shot->offset_x = Reader_ReadF32(reader);
    shot->offset_y = Reader_ReadF32(reader);
    shot->size_x = Reader_ReadF32(reader);
    shot->size_y = Reader_ReadF32(reader);
    shot->angle = Reader_ReadF32(reader);
    shot->speed = Reader_ReadF32(reader);
    shot->damage = Reader_ReadI16(reader);
    Reader_Skip(reader, 2);
    shot->option = Reader_ReadI16(reader);
    shot->type = Reader_ReadI16(reader);
    shot->script = Reader_ReadI16(reader);
    shot->sound = Reader_ReadI16(reader);
    const uint32_t fire = Reader_ReadU32(reader);
    const uint32_t update = Reader_ReadU32(reader);
    const uint32_t draw = Reader_ReadU32(reader);
    const uint32_t hit = Reader_ReadU32(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(fire >= SHOT_FIRE_COUNT, "fire callback %u is unknown", fire);
    FAIL_IF(update >= SHOT_UPDATE_COUNT, "update %u is unknown", update);
    FAIL_IF(draw >= SHOT_DRAW_COUNT, "draw callback %u is unknown", draw);
    FAIL_IF(hit >= SHOT_HIT_COUNT, "hit callback %u is unknown", hit);
    FAIL_IF(
        shot->option < 0 || shot->option > PLAYER_OPTION_COUNT,
        "option %d is unknown", shot->option);
    shot->fire = callbacks->fire[fire];
    shot->update = callbacks->update[update];
    shot->draw = callbacks->draw[draw];
    shot->hit = callbacks->hit[hit];
    return OK;
}

// Reads the shots at offset up to the one whose frame is below 0, which
// may be the first.
static RESULT M_ReadTable(
    READER *const reader, const uint32_t offset,
    const SHOT_CALLBACKS *const callbacks, SHOT_TABLE *const table)
{
    Reader_Seek(reader, offset);
    int32_t count = 0;
    while (Reader_Remaining(reader) >= M_SHOT_SIZE) {
        if (Reader_ReadI16(reader) < 0) {
            break;
        }
        Reader_Skip(reader, M_SHOT_SIZE - 2);
        count++;
    }
    MUST(Reader_Result(reader));
    if (count == 0) {
        return OK;
    }
    SHOT *const shots = Mem_AllocArrZ((size_t)count, sizeof(SHOT));
    table->shots = shots;
    table->count = count;
    Reader_Seek(reader, offset);
    for (int32_t i = 0; i < count; i++) {
        MUST(M_ReadShot(reader, callbacks, &shots[i]), "shot %d", i);
    }
    return OK;
}

static RESULT M_Read(READER *const reader, SHOT_TYPE *const shot_type)
{
    Reader_Skip(reader, 2);
    shot_type->table_count = Reader_ReadU16(reader);
    shot_type->hitbox_size = Reader_ReadF32(reader);
    shot_type->graze_size = Reader_ReadF32(reader);
    Reader_Skip(reader, 4);
    shot_type->near_size = Reader_ReadF32(reader);
    shot_type->speed = Reader_ReadF32(reader);
    shot_type->speed_focused = Reader_ReadF32(reader);
    Reader_Skip(reader, 8);
    shot_type->charge_speed = Reader_ReadF32(reader);
    shot_type->charge_frames = Reader_ReadF32(reader);
    Reader_ReadBytes(
        reader, shot_type->spell_names, sizeof(shot_type->spell_names));
    MUST(Reader_Result(reader));
    for (int32_t i = 0; i < 3; i++) {
        shot_type->spell_names[i][SHOT_TYPE_SPELL_NAME_SIZE - 1] = '\0';
    }
    // The original multiplies fsin's result before rounding it, on its
    // loading thread, whose x87 keeps 53 bits: in double, rounded once.
    const double diagonal = sin((double)MATH_QUARTER_PI);
    shot_type->speed_diagonal = (float)(diagonal * shot_type->speed);
    shot_type->speed_diagonal_focused =
        (float)(diagonal * shot_type->speed_focused);
    FAIL_IF(
        shot_type->table_count < 2, "the file has %d tables",
        shot_type->table_count);
    Reader_Seek(reader, M_HEADER_SIZE);
    FAIL_IF(
        (size_t)shot_type->table_count * M_TABLE_SIZE
            > Reader_Remaining(reader),
        "%d tables do not fit", shot_type->table_count);
    shot_type->tables =
        Mem_AllocArrZ((size_t)shot_type->table_count, sizeof(SHOT_TABLE));
    SHOT_CALLBACKS callbacks = {};
    Player_GatherShotCallbacks(&callbacks);
    for (int32_t i = 0; i < shot_type->table_count; i++) {
        Reader_Seek(reader, M_HEADER_SIZE + (size_t)i * M_TABLE_SIZE);
        const uint32_t offset = Reader_ReadU32(reader);
        SHOT_TABLE *const table = &shot_type->tables[i];
        MUST(M_ReadTable(reader, offset, &callbacks, table), "table %d", i);
    }
    return OK;
}

RESULT Player_ReadShotType(READER *const reader, SHOT_TYPE *const out)
{
    *out = (SHOT_TYPE) {};
    const RESULT result = M_Read(reader, out);
    if (!IS_OK(result)) {
        Player_FreeShotType(out);
    }
    return result;
}

RESULT Player_LoadShotType(const char *const path, SHOT_TYPE *const out)
{
    *out = (SHOT_TYPE) {};
    READER reader;
    MUST(Vfs_Open(Host_GetFiles(), path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT result = Player_ReadShotType(&reader, out);
    Reader_Close(&reader);
    return Result_Prefix(result, "%s", path);
}

void Player_FreeShotType(SHOT_TYPE *const shot_type)
{
    if (shot_type->tables != nullptr) {
        for (int32_t i = 0; i < shot_type->table_count; i++) {
            Mem_Free((void *)shot_type->tables[i].shots);
        }
        Mem_Free(shot_type->tables);
    }
    *shot_type = (SHOT_TYPE) {};
}
