#include "tests/test.h"
#include "tests/th01/th01_world.h"
#include "th01/stage_objects.h"

#include "core/base/arena.h"
#include "core/io/reader.h"

#include <string.h>

#define M_SIZE (22 + 5 * 250)

TEST(scene_names_come_from_requested_id_not_header)
{
    Th01Test_ResetWorld();
    ARENA arena;
    Arena_Create(&arena, "group", 65536);
    uint8_t bytes[M_SIZE] = {};
    memset(bytes, 0xff, 22);
    bytes[22 + 4 * 250] = 8;
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    STAGE_GROUP group;
    CHECK(Result_Ignore(StageAssets_LoadGroupReader(
        &reader, 2, Arena_Allocator(&arena), &group)));
    CHECK_EQ_STR(group.background, "ST2.GRP");
    CHECK_EQ_STR(group.music, "ST2.MDT");
    CHECK_EQ_INT(group.id, 2);
    CHECK(group.layouts.stages[4].cells[0][0].card);
    CHECK_EQ_INT(Reader_Remaining(&reader), 0);
    Reader_Close(&reader);
    Arena_Free(&arena);
}

TEST(cached_activation_borrows_independent_layouts)
{
    Th01Test_ResetWorld();
    ARENA arena;
    Arena_Create(&arena, "groups", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&arena);
    Video_Init(allocator);
    StageObjects_Prepare(allocator);
    PTN sprites = { .count = 32, .pixels = Arena_Alloc(&arena, 32 * 1024) };
    memset(sprites.pixels, PTN_TRANSPARENT, 32 * 1024);
    STAGE_GROUP cache[STAGE_GROUP_COUNT];
    for (uint8_t id = 0; id < STAGE_GROUP_COUNT; id++) {
        uint8_t bytes[M_SIZE] = {};
        bytes[22 + id / 4] = (uint8_t)(8 >> (id % 4));
        READER reader;
        Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
        CHECK(Result_Ignore(StageAssets_LoadGroupReader(
            &reader, id, Arena_Allocator(&arena), &cache[id])));
        Reader_Close(&reader);
    }
    const size_t used = arena.used;
    StageObjects_InitGroup();
    arena.capacity = arena.used;
    const uint8_t ids[] = { 1, 2, 1, 6, 0 };
    for (size_t i = 0; i < sizeof(ids); i++) {
        const uint8_t id = ids[i];
        StageObjects_ActivateGroup(&cache[id]);
        CHECK_EQ_INT(cache[id].background[2], '0' + id);
        StageObjects_BeginGroupStage(0, true, &sprites);
        CHECK_EQ_INT(g_StageObjects->card_count, 1);
        CHECK_EQ_INT(g_StageObjects->cards[0].left, id * 32);
        CHECK_EQ_INT(g_StageObjects->cards[0].top, 64);
    }
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(invalid_or_truncated_scenes_allocate_nothing)
{
    Th01Test_ResetWorld();
    ARENA arena;
    Arena_Create(&arena, "group", 65536);
    uint8_t bytes[M_SIZE] = {};
    READER reader;
    Reader_OpenBuffer(&reader, bytes, 22, nullptr);
    STAGE_GROUP out = { .id = 6 };
    CHECK(!Result_Ignore(StageAssets_LoadGroupReader(
        &reader, 1, Arena_Allocator(&arena), &out)));
    CHECK(out.layouts.stages == nullptr);
    CHECK_EQ_INT(out.id, 0);
    CHECK_EQ_INT(arena.used, 0);
    Reader_Close(&reader);
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    CHECK(!Result_Ignore(StageAssets_LoadGroupReader(
        &reader, 7, Arena_Allocator(&arena), &out)));
    CHECK_EQ_INT(arena.used, 0);
    Reader_Close(&reader);
    Arena_Free(&arena);
}
