#include "tests/test.h"
#include "tests/th01/th01_video.h"
#include "th01/boss.h"
#include "th01/orb.h"

#include "core/base/arena.h"

#include <string.h>

// Draws the entity's slot in row top of page 0 and returns its first pixel.
static uint8_t M_PutRow(const BOSS_ENTITY *const entity, const int16_t top)
{
    BossEntity_Put(entity, 0, top, 0);
    return Th01Test_Pixel(0, 0, top);
}

// Places the Orb so that its previous position is (previous_left,
// previous_top) and its current one (left, top).
static void M_PlaceOrb(
    const int16_t previous_left, const int16_t previous_top, const int16_t left,
    const int16_t top)
{
    Orb_Init();
    Orb_Teleport(previous_left, previous_top);
    Orb_KeepPosition();
    Orb_Teleport(left, top);
}

TEST(shared_slots_rebind_without_changing_other_metadata)
{
    ARENA arena;
    Arena_Create(&arena, "entity", 1024 * 1024);
    Video_Init(Arena_Allocator(&arena));
    uint8_t first_pixels[16];
    uint8_t second_pixels[16];
    uint8_t coverage[16];
    memset(first_pixels, 1, sizeof(first_pixels));
    memset(second_pixels, 2, sizeof(second_pixels));
    memset(coverage, 1, sizeof(coverage));
    const BOS first = { 16, 1, 1, first_pixels, coverage };
    const BOS second = { 16, 1, 1, second_pixels, coverage };
    BossEntity_InitAll();
    BOSS_ENTITY a = { .image = 5, .left = 100 };
    BOSS_ENTITY b = { .image = 3, .left = 200 };
    CHECK(IS_OK(BossEntity_Bind(&a, 2, &first)));
    BossEntity_CopyMetadata(&b, &a);
    CHECK_EQ_INT(b.image, 3);
    CHECK_EQ_INT(b.left, 200);
    CHECK_EQ_INT(b.sprites.slot, 2);
    CHECK(IS_OK(BossEntity_Bind(&a, 2, &second)));
    CHECK_EQ_INT(M_PutRow(&b, 0), 2);
    CHECK_EQ_INT(a.image, 5);
    BOSS_ANIMATION animation = {};
    CHECK(IS_OK(BossAnimation_Bind(&animation, 1, &first)));
    animation.top = 1;
    BossAnimation_Put(&animation);
    CHECK_EQ_INT(Th01Test_Pixel(0, 0, 1), 1);
    CHECK_EQ_INT(M_PutRow(&b, 2), 2);
    BOS invalid = first;
    invalid.count = 28;
    RESULT result = BossEntity_Bind(&a, 2, &invalid);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK_EQ_INT(M_PutRow(&b, 3), 2);
    CHECK_EQ_INT(a.sprites.count, 1);
    result = BossAnimation_Bind(&animation, 2, &first);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Arena_Free(&arena);
}

TEST(orb_hit_uses_previous_position_and_inclusive_edges)
{
    BOSS_ENTITY entity = { .left = 100, .top = 120 };
    BossEntity_SetOrbHitbox(&entity, (BOSS_BOUNDS) { 0, 96, 0, 96 });
    M_PlaceOrb(92, 112, 600, 368);
    CHECK(BossEntity_HitTestOrb(&entity));
    M_PlaceOrb(172, 192, 600, 368);
    CHECK(BossEntity_HitTestOrb(&entity));
    M_PlaceOrb(173, 192, 600, 368);
    CHECK(!BossEntity_HitTestOrb(&entity));
    M_PlaceOrb(92, 192, 600, 368);
    entity.orb_inactive = true;
    CHECK(!BossEntity_HitTestOrb(&entity));
}

TEST(movement_wraps_then_applies_both_clamp_edges)
{
    BOSS_ENTITY entity = {
        .previous_left = 7,
        .previous_top = 9,
        .image = 3,
    };
    BossEntity_SetPosition(
        &entity, 32760, -32760, (BOSS_BOUNDS) { -30000, 30000, 100, -100 });
    CHECK_EQ_INT(entity.previous_left, 7);
    CHECK_EQ_INT(entity.previous_top, 9);
    BossEntity_InitAll();
    BossEntity_LockedMovePut(&entity, 16, -16, 2, false);
    CHECK_EQ_INT(entity.left, -30000);
    CHECK_EQ_INT(entity.top, -100);
    CHECK_EQ_INT(entity.previous_left, 32760);
    CHECK_EQ_INT(entity.previous_top, -32760);
    CHECK_EQ_INT(entity.image, 3);
    CHECK_EQ_INT(entity.lock_frame, 1);
}
