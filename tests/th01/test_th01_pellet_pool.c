#include "tests/test.h"
#include "tests/th01/th01_world.h"
#include "th01/hud.h"
#include "th01/input.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/shot_pool.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    PELLET_ASSETS assets;
    PTN stage;
    uint8_t stage_pixels[2048];
} FIXTURE;

// Places the Orb in a portal, where it neither moves nor collides.
static void M_PlaceOrb(const int16_t left, const int16_t top)
{
    Orb_Teleport(left, top);
    Orb_EnterPortal();
}

// Leaves an idle shot at left and top: the Orb stops it without decay.
static void M_IdleShot(const int16_t left, const int16_t top)
{
    Orb_Teleport(left, top);
    CHECK(ShotPool_Add(left, (int16_t)(top + 12)));
    const PTN sprites = {};
    ShotPool_UpdateAndRender(&sprites);
    CHECK(!g_ShotPool->slots[0].moving);
    CHECK_EQ_INT(g_ShotPool->slots[0].decay_frame, 0);
}

static void M_Init(FIXTURE *const f)
{
    *f = (FIXTURE) {};
    Th01Test_ResetWorld();
    Video_Init(&g_HeapAllocator);
    M_PlaceOrb(500, 100);
    Player_MoveTo(300);
    Random_Seed(1);
    f->stage = (PTN) { .count = 2, .pixels = f->stage_pixels };
}

static void M_Free(FIXTURE *const f)
{
    Mem_Free(g_Video->pages[0]);
}

static void M_Add(FIXTURE *const f, const int16_t left, const int16_t top)
{
    PelletPool_AddSingle(0, left, top, 64, 16, PELLET_REGULAR, 0, 0, 0);
}

TEST(all_groups_have_source_counts_angles_and_rng)
{
    Player_Init();
    Player_MoveTo(300);
    for (int32_t group = 1; group <= 30; group++) {
        PelletPool_Init();
        Random_Seed(1);
        PelletPool_AddGroup(0, 300, 100, (PELLET_GROUP)group, 64);
        const int32_t count = group == 1 || group == 12 || group >= 29 //
            ? 1
            : group < 12 //
                ? 0
                : 2 + ((group - 13) % 8) / 2;
        CHECK_EQ_INT(
            g_PelletPool->alive_count_excluding_clouds_after_reset, count);
        for (int32_t i = 0; i < 100; i++) {
            CHECK(g_PelletPool->slots[i].moving == (i < count));
        }
        if (group < 29) {
            CHECK_EQ_INT(g_Random->seed, 1);
        } else {
            RANDOM_STATE expected_rng = { .seed = 1 };
            RandomState_U15(&expected_rng);
            CHECK_EQ_INT(g_Random->seed, expected_rng.seed);
        }
    }
    const int32_t angles[4] = { 72, 56, 88, 40 };
    PelletPool_Init();
    Random_Seed(1);
    PelletPool_AddGroup(0, 300, 100, PELLET_GROUP_FOUR_WIDE, 64);
    for (int32_t i = 0; i < 4; i++) {
        const MATH16_VECTOR v = Math16_ToVector(64, angles[i]);
        CHECK_EQ_INT(g_PelletPool->slots[i].velocity.x, v.x);
        CHECK_EQ_INT(g_PelletPool->slots[i].velocity.y, v.y);
    }
}

TEST(spawn_reuses_selective_fields_and_obeys_real_pool)
{
    FIXTURE f;
    M_Init(&f);
    PelletPool_AddSingle(0, -10, 40, 16, 0, PELLET_SLING_AIMED, 32, 0, 0);
    CHECK(g_PelletPool->slots[0].moving);
    CHECK_EQ_INT(g_PelletPool->slots[0].previous_left, -1);
    PelletPool_EraseAndResetMoving();
    CHECK(!g_PelletPool->slots[0].moving);
    PelletPool_AddGroup(0, 100, 100, PELLET_GROUP_SINGLE, 16);
    CHECK_EQ_INT(g_PelletPool->slots[0].motion_type, PELLET_SLING_AIMED);
    CHECK_EQ_INT(g_PelletPool->slots[0].speed, 32);
    PelletPool_Init();
    for (int32_t i = 0; i < 100; i++) {
        M_Add(&f, 100, i == 99 ? 399 : 200);
    }
    Random_Seed(1);
    PelletPool_AddGroup(0, 100, 100, PELLET_GROUP_RANDOM_WIDE, 16);
    CHECK_EQ_INT(g_Random->seed, 1);
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK(!g_PelletPool->slots[99].moving);
    CHECK_EQ_INT(g_PelletPool->alive_count_excluding_clouds_after_reset, 99);
    PelletPool_AddGroup(0, 100, 100, PELLET_GROUP_RANDOM_WIDE, 16);
    CHECK(g_PelletPool->slots[99].moving);
    CHECK_EQ_INT(g_PelletPool->alive_count_excluding_clouds_after_reset, 100);
    M_Free(&f);
}

TEST(cloud_reset_retains_delay_and_activation_moves_same_tick)
{
    FIXTURE f;
    M_Init(&f);
    PelletPool_SpawnWithCloud(true);
    M_Add(&f, 100, 100);
    PelletPool_EraseAndResetMoving();
    CHECK_EQ_INT(g_PelletPool->alive_count_excluding_clouds_after_reset, 0);
    const PELLET *const p = &g_PelletPool->slots[0];
    for (int32_t i = 2; i <= 8; i++) {
        PelletPool_UpdateAndRender(&f.assets, &f.stage);
        CHECK_EQ_INT(p->cloud_frame, i);
        CHECK(!p->moving);
        CHECK_EQ_INT(p->age, 0);
    }
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK(p->moving);
    CHECK_EQ_INT(p->cloud_frame, 0);
    CHECK_EQ_INT(p->top, 101 * 16);
    CHECK_EQ_INT(p->age, 1);
    M_Free(&f);
}

TEST(shot_hit_then_clip_decrements_twice_and_updates_shots_once)
{
    FIXTURE f;
    M_Init(&f);
    M_Add(&f, 100, 399);
    ShotPool_Add(100, 399);
    ShotPool_Add(200, 200);
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK(!g_PelletPool->slots[0].moving);
    CHECK_EQ_INT(g_PelletPool->alive_count_excluding_clouds_after_reset, -1);
    CHECK(!g_ShotPool->slots[0].moving);
    CHECK_EQ_INT(g_ShotPool->slots[0].decay_frame, 2);
    CHECK_EQ_INT(g_ShotPool->slots[1].top, 188);
    M_Free(&f);
}

TEST(interlace_skips_orb_but_not_movement_age_or_lethal_hits)
{
    FIXTURE f;
    M_Init(&f);
    PelletPool_Interlace();
    M_Add(&f, 310, 368);
    M_PlaceOrb(310, 369);
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK(g_Player->is_hit);
    CHECK(!g_PelletPool->slots[0].moving);
    CHECK_EQ_INT(g_PelletPool->slots[0].age, 1);
    CHECK_EQ_INT(g_PelletPool->destroy_score_delta, 0);
    M_Free(&f);
}

TEST(stale_idle_shot_can_suppress_orb_and_deflection)
{
    FIXTURE f;
    M_Init(&f);
    M_Add(&f, 100, 100);
    M_IdleShot(115, 101);
    M_PlaceOrb(100, 101);
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK(g_PelletPool->slots[0].not_rendered);
    CHECK_EQ_INT(g_PelletPool->slots[0].decay_frame, 0);
    CHECK_EQ_INT(g_PelletPool->destroy_score_delta, 0);
    ShotPool_Init();
    M_IdleShot(115, 0);
    M_PlaceOrb(100, 101);
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK_EQ_INT(g_PelletPool->slots[0].decay_frame, 2);
    CHECK_EQ_INT(g_PelletPool->destroy_score_delta, 10);
    M_Free(&f);
}

TEST(deflection_is_invisible_and_decay_ends_after_frame_21)
{
    FIXTURE f;
    M_Init(&f);
    for (int32_t i = 0; i < 6553; i++) {
        M_Add(&f, 100, 200);
        if (i % 100 == 99 || i == 6552) {
            PelletPool_Decay();
            PelletPool_EraseAndResetMoving();
        }
    }
    CHECK_EQ_INT(g_PelletPool->destroy_score_delta, 65530);
    M_Add(&f, 299, 350);
    // A bomb deflects from its first frame.
    uint8_t pixels[4 * 1024] = {};
    const PTN miko = { .count = 4, .pixels = pixels };
    const PLAYER_SPRITES sprites = { .miko = &miko };
    PLAYER_BOMB_CONTINUATION continuation = {};
    ARENA arena;
    Arena_Create(&arena, "hud", 64 * 1024);
    Hud_Init(Arena_Allocator(&arena));
    Player_SetBombs(1);
    Input_Clear();
    const INPUT_SAMPLE both = { .shot = true, .strike = true };
    Input_SenseGame(&both, false);
    Input_SenseGame(&(INPUT_SAMPLE) {}, false);
    Input_SenseGame(&both, false);
    CHECK_EQ_INT(
        Player_BeginUpdate(&continuation, &sprites),
        PLAYER_UPDATE_BOMB_PRESSED);
    CHECK_EQ_INT(
        Player_BeginUpdate(&continuation, &sprites),
        PLAYER_UPDATE_BOMB_PENDING);
    Player_FinishBombUpdate(&continuation, &sprites, false);
    CHECK(g_Player->deflecting);
    M_PlaceOrb(500, 100);
    Arena_Free(&arena);
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK(g_PelletPool->slots[0].not_rendered);
    CHECK_EQ_INT(g_PelletPool->slots[0].velocity.x, -128);
    CHECK_EQ_INT(g_PelletPool->slots[0].velocity.y, 0);
    PelletPool_Decay();
    CHECK_EQ_INT(g_PelletPool->slots[0].velocity.x, -85);
    CHECK_EQ_INT(g_PelletPool->slots[0].velocity.y, 0);
    CHECK_EQ_INT(g_PelletPool->destroy_score_delta, 4);
    for (int32_t i = 2; i <= 21; i++) {
        PelletPool_UpdateAndRender(&f.assets, &f.stage);
        CHECK(g_PelletPool->slots[0].moving);
        CHECK_EQ_INT(g_PelletPool->slots[0].decay_frame, i);
    }
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK(!g_PelletPool->slots[0].moving);
    CHECK_EQ_INT(g_PelletPool->slots[0].decay_frame, 0);
    M_Free(&f);
}

TEST(sling_retains_direction_and_retargets_only_after_full_turn)
{
    FIXTURE f;
    M_Init(&f);
    PelletPool_AddSingle(0, 300, 180, 0, 32, PELLET_SLING_AIMED, 16, 0, 0);
    const PELLET *const p = &g_PelletPool->slots[0];
    // Seeds the first draw odd, which picks direction 2.
    uint32_t seed = 0;
    RANDOM_STATE drawn = { .seed = seed };
    while ((RandomState_U15(&drawn) & 1) == 0) {
        seed++;
        drawn.seed = seed;
    }
    Random_Seed(seed);
    for (int32_t i = 0; i < 100 && p->angle != 248; i++) {
        PelletPool_UpdateAndRender(&f.assets, &f.stage);
    }
    CHECK_EQ_INT(p->angle, 248);
    CHECK_EQ_INT(p->sling_direction, 2);
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    const MATH16_VECTOR v = Math16_ToVector(16, 248);
    CHECK_EQ_INT(p->velocity.x, v.y);
    CHECK_EQ_INT(p->velocity.y, v.x);
    CHECK_EQ_INT(p->angle, 256);
    CHECK_EQ_INT(p->from_group, 0);
    PelletPool_UpdateAndRender(&f.assets, &f.stage);
    CHECK_EQ_INT(p->angle, 0);
    CHECK_EQ_INT(p->from_group, PELLET_GROUP_SINGLE_AIMED);
    CHECK_EQ_INT(g_Random->seed, drawn.seed);
    M_Free(&f);
}

TEST(speed_tuning_wraps_product_and_helpers_keep_asymmetric_cap)
{
    PelletPool_Init();
    PelletPool_SetSpeed(20);
    PelletPool_AddSingle(3, 100, 100, 0, 2000, PELLET_REGULAR, 0, 0, 0);
    CHECK_EQ_INT(g_PelletPool->slots[0].velocity.x, 1389);
    PelletPool_SetSpeed(20);
    PelletPool_SpeedLower(5, -3);
    CHECK_EQ_INT(g_PelletPool->speed, 5);
    PelletPool_SpeedLower(5, -30);
    CHECK_EQ_INT(g_PelletPool->speed, -15);
    PelletPool_SpeedRaise(40);
    CHECK_EQ_INT(g_PelletPool->speed, 20);
}
