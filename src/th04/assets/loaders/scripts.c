#include "th04/assets/loaders/scripts.h"

#include "core/base/cp932.h"

#include <string.h>

static RESULT M_ParseStage(
    READER *const reader, STAGE_SCRIPT *const stage, STAGE_WAVE *const waves,
    STAGE_SPAWN *const spawns)
{
    Reader_Skip(reader, 2);
    stage->order_count = Reader_ReadU8(reader);
    stage->order = Reader_Borrow(reader, stage->order_count);
    stage->speed_count = Reader_ReadU8(reader);
    stage->speeds = Reader_Borrow(reader, stage->speed_count);
    MUST(Reader_Result(reader));
    FAIL_IF(
        stage->order_count < 5 || stage->speed_count <= stage->order_count
            || stage->speeds[stage->order_count] != 0,
        "Invalid STD map order or speeds");
    stage->script_count = Reader_ReadU8(reader);
    FAIL_IF(
        stage->script_count == 0 || stage->script_count > 32,
        "Invalid STD script count");
    for (size_t i = 0; i < stage->script_count; i++) {
        ENEMY_SCRIPT *const script = &stage->scripts[i];
        script->size = Reader_ReadU8(reader);
        script->offset = (uint16_t)(Reader_Tell(reader) - 3);
        script->bytes = Reader_Borrow(reader, script->size);
        MUST(Reader_Result(reader));
        FAIL_IF(script->size == 0, "Empty STD enemy script");
    }
    Reader_Skip(reader, 1);
    stage->wave_count = 0;
    stage->spawn_count = 0;
    while (true) {
        const uint16_t offset = (uint16_t)(Reader_Tell(reader) - 3);
        const uint16_t frame = Reader_ReadU16(reader);
        MUST(Reader_Result(reader));
        if (frame == 0) {
            stage->terminator = offset;
            return OK;
        }
        const uint8_t count = Reader_ReadU8(reader);
        MUST(Reader_Result(reader));
        FAIL_IF(
            count == 0 || (size_t)count * 8 > Reader_Remaining(reader),
            "Invalid STD spawn extent");
        if (waves != nullptr) {
            waves[stage->wave_count] = (STAGE_WAVE) {
                .frame = frame,
                .offset = offset,
                .first_spawn = stage->spawn_count,
                .spawn_count = count,
            };
        }
        stage->wave_count++;
        for (size_t i = 0; i < count; i++) {
            STAGE_SPAWN spawn = {
                .offset = (uint16_t)(Reader_Tell(reader) - 3),
            };
            spawn.script = Reader_ReadU8(reader);
            spawn.x = Reader_ReadI16(reader);
            spawn.y = Reader_ReadI16(reader);
            spawn.item = Reader_ReadU8(reader);
            Reader_Skip(reader, 2);
            FAIL_IF(
                spawn.script >= stage->script_count,
                "STD spawn references missing script");
            if (spawns != nullptr) {
                spawns[stage->spawn_count] = spawn;
            }
            stage->spawn_count++;
        }
    }
}

RESULT Scripts_LoadStage(
    READER *const reader, const ALLOCATOR *const allocator,
    STAGE_SCRIPT *const out)
{
    memset(out, 0, sizeof(*out));
    const size_t start = Reader_Tell(reader);
    const size_t size = (size_t)Reader_ReadU16(reader) + 2;
    MUST(Reader_Result(reader));
    FAIL_IF(
        size < 5 || size - 2 > Reader_Remaining(reader), "Invalid STD extent");
    Reader_Seek(reader, start);
    uint8_t *const scratch = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(scratch);
        return result;
    }
    READER view;
    Reader_OpenBuffer(&view, scratch, size, nullptr);
    STAGE_SCRIPT stage = {};
    result = M_ParseStage(&view, &stage, nullptr, nullptr);
    Reader_Close(&view);
    if (!IS_OK(result)) {
        Mem_Free(scratch);
        return result;
    }
    uint8_t *const storage = Allocator_Alloc(allocator, size);
    memcpy(storage, scratch, size);
    Mem_Free(scratch);
    STAGE_WAVE *const waves = stage.wave_count == 0
        ? nullptr
        : Allocator_Alloc(allocator, stage.wave_count * sizeof(*waves));
    STAGE_SPAWN *const spawns = stage.spawn_count == 0
        ? nullptr
        : Allocator_Alloc(allocator, stage.spawn_count * sizeof(*spawns));
    Reader_OpenBuffer(&view, storage, size, nullptr);
    result = M_ParseStage(&view, &stage, waves, spawns);
    Reader_Close(&view);
    stage.storage = storage;
    stage.storage_size = size;
    stage.waves = waves;
    stage.spawns = spawns;
    if (!IS_OK(result)) {
        Scripts_FreeStage(&stage, allocator);
        return result;
    }
    *out = stage;
    return OK;
}

void Scripts_FreeStage(
    STAGE_SCRIPT *const stage, const ALLOCATOR *const allocator)
{
    if (stage->storage != nullptr) {
        Allocator_Free(allocator, (void *)stage->storage, stage->storage_size);
    }
    if (stage->waves != nullptr) {
        Allocator_Free(
            allocator, (void *)stage->waves,
            stage->wave_count * sizeof(*stage->waves));
    }
    if (stage->spawns != nullptr) {
        Allocator_Free(
            allocator, (void *)stage->spawns,
            stage->spawn_count * sizeof(*stage->spawns));
    }
    memset(stage, 0, sizeof(*stage));
}

static RESULT M_ParseMap(
    READER *const reader, MAP_SECTION *const sections, uint8_t *const required)
{
    for (size_t section = 0; section < Reader_Size(reader) / 320; section++) {
        for (size_t row = 0; row < 5; row++) {
            for (size_t column = 0; column < 24; column++) {
                const uint16_t address = Reader_ReadU16(reader);
                FAIL_IF(address < 72, "Invalid MAP tile address");
                const uint32_t relative = address - 72;
                FAIL_IF(
                    relative % 2 != 0 || relative % 1280 > 6
                        || relative / 1280 >= 25,
                    "Invalid MAP tile address");
                const uint8_t tile =
                    (uint8_t)((relative % 1280) / 2 * 25 + relative / 1280);
                if (tile >= *required) {
                    *required = tile + 1;
                }
                sections[section].tiles[row][column] = tile;
            }
            Reader_Skip(reader, 16);
        }
    }
    return Reader_Result(reader);
}

RESULT Scripts_LoadMap(
    READER *const reader, const ALLOCATOR *const allocator,
    STAGE_MAP *const out)
{
    memset(out, 0, sizeof(*out));
    const uint16_t size = Reader_ReadU16(reader);
    Reader_Skip(reader, 6);
    MUST(Reader_Result(reader));
    FAIL_IF(
        size == 0 || size % 320 != 0 || size / 320 > 32
            || size > Reader_Remaining(reader),
        "Invalid MAP section extent");
    READER view = Reader_Slice(reader, size);
    MAP_SECTION sections[32];
    STAGE_MAP map = { .count = size / 320 };
    MUST(M_ParseMap(&view, sections, &map.required_tile_count));
    MAP_SECTION *const storage =
        Allocator_Alloc(allocator, map.count * sizeof(*storage));
    memcpy(storage, sections, map.count * sizeof(*storage));
    map.sections = storage;
    *out = map;
    return OK;
}

void Scripts_FreeMap(STAGE_MAP *const map, const ALLOCATOR *const allocator)
{
    if (map->sections != nullptr) {
        Allocator_Free(
            allocator, (void *)map->sections,
            map->count * sizeof(*map->sections));
    }
    memset(map, 0, sizeof(*map));
}

RESULT Scripts_ValidateStage(
    const STAGE_SCRIPT *const stage, const STAGE_MAP *const map)
{
    FAIL_IF(
        stage->storage == nullptr || map->sections == nullptr,
        "Stage resources are not loaded");
    for (size_t i = 0; i < stage->order_count; i++) {
        FAIL_IF(
            stage->order[i] >= map->count,
            "STD order references missing MAP section");
    }
    return OK;
}

RESULT Scripts_LoadDemo(
    READER *const reader, const ALLOCATOR *const allocator,
    DEMO_DATA *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        Reader_Remaining(reader) != 8000, "Demo requires two 4000-byte banks");
    uint8_t *const bytes = Reader_ReadAlloc(reader, 8000, allocator);
    MUST(Reader_Result(reader));
    out->actions = bytes;
    out->focus = bytes + 4000;
    return OK;
}

void Scripts_FreeDemo(DEMO_DATA *const demo, const ALLOCATOR *const allocator)
{
    if (demo->actions != nullptr) {
        Allocator_Free(allocator, (void *)demo->actions, 8000);
    }
    memset(demo, 0, sizeof(*demo));
}

RESULT Scripts_LoadText(
    READER *const reader, const ALLOCATOR *const allocator,
    SCRIPT_TEXT *const out)
{
    memset(out, 0, sizeof(*out));
    const size_t size = Reader_Remaining(reader);
    FAIL_IF(size > 65535, "Text script exceeds 65535 bytes");
    char *const bytes = Reader_ReadAlloc(reader, size, &g_HeapAllocator);
    RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        Mem_Free(bytes);
        return result;
    }
    char *text;
    result = Cp932_Decode(bytes, size, &text);
    Mem_Free(bytes);
    MUST(result);
    const size_t length = strlen(text);
    char *const storage = Allocator_Alloc(allocator, length + 1);
    memcpy(storage, text, length + 1);
    Mem_Free(text);
    out->text = storage;
    out->size = length;
    return OK;
}

void Scripts_FreeText(SCRIPT_TEXT *const text, const ALLOCATOR *const allocator)
{
    if (text->text != nullptr) {
        Allocator_Free(allocator, (void *)text->text, text->size + 1);
    }
    memset(text, 0, sizeof(*text));
}
