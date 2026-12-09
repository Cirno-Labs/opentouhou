#include "tests/pc98/fakes/zun/random.h"
#include "tests/test.h"
#include "th03/bullet_pool.h"
#include "th03/collision.h"
#include "th03/combat.h"
#include "th03/display/video.h"
#include "th03/player.h"

#include "core/base/arena.h"

typedef struct {
    PI_IMAGE normal[2];
    PI_IMAGE extra[2];
    PI_IMAGE frame;
} FIXTURE;

static FIXTURE M_Begin(ARENA *const arena)
{
    Arena_Create(arena, "bullet pictures", 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    FIXTURE fixture = {};
    for (uint8_t player = 0; player < 2; player++) {
        uint8_t *const normal = Arena_Alloc(arena, 320 * 16);
        uint8_t *const extra = Arena_Alloc(arena, 320 * 144);
        memset(normal, 0, 320 * 16);
        memset(extra, 0, 320 * 144);
        for (uint8_t cel = 0; cel < 4; cel++) {
            for (uint8_t y = 0; y < 16; y++) {
                memset(
                    normal + y * 320 + 64 + cel * 16, 1 + player * 5 + cel, 16);
                memset(extra + (128 + y) * 320 + cel * 16, 12 + player, 16);
            }
        }
        fixture.normal[player] =
            (PI_IMAGE) { .width = 320, .height = 16, .pixels = normal };
        fixture.extra[player] =
            (PI_IMAGE) { .width = 320, .height = 144, .pixels = extra };
    }
    uint8_t *const frame = Arena_Alloc(arena, 640 * 48);
    memset(frame, 0, 640 * 48);
    for (uint8_t y = 0; y < 32; y++) {
        memset(frame + y * 640 + 528, 2, 32);
    }
    fixture.frame = (PI_IMAGE) { .width = 640, .height = 48, .pixels = frame };
    const uint8_t characters[2] = { 0, 0 };
    Player_Init(characters);
    Random_Reset();
    Player_BeginRound((const uint16_t[2]) { 0, 0 });
    RANDOM_STATE state = *g_Random;
    for (size_t i = 0; i < 256; i++) {
        state.ring[i] = (uint8_t)(i * 13 + 7);
    }
    state.cursor = 255;
    FakeRandom_Set(&state);
    BulletPool_Init();
    BulletPool_BeginRound();
    BulletPool_BeginUpdate();
    BulletPool_SetOrigin(0, (MATH16_VECTOR) { 2304, 5376 });
    BulletPool_SetType(BULLET_STANDARD);
    BulletPool_SetPattern(BULLET_SINGLE);
    BulletPool_SetSpeed(32);
    return fixture;
}

static void M_Add(const uint8_t source_player)
{
    const int16_t shifts[2] = { 0, 0 };
    BulletPool_Add(source_player, 0, 0, shifts);
}

static void M_Draw(const FIXTURE *const fixture)
{
    const BULLET_IMAGES images = {
        .normal = { &fixture->normal[0], &fixture->normal[1] },
        .extra = { &fixture->extra[0], &fixture->extra[1] },
        .frame = &fixture->frame,
    };
    const int16_t shifts[2] = { 0, 0 };
    BulletPool_Draw(&images, shifts);
}

TEST(standard_picture_uses_the_attacker_bank_and_the_destination_field)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    BulletPool_SetOrigin(1, (MATH16_VECTOR) { 2304, 5376 });
    M_Add(0);
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 472], 1);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 152], 0);
    BulletPool_BeginRound();
    M_Add(1);
    Video_Clear();
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 472], 6);
    Arena_Free(&arena);
}

TEST(custom_falling_bullets_keep_the_selected_extra_picture)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    BulletPool_SetType(BULLET_ACCELERATING_CUSTOM);
    BulletPool_SetGravity();
    BulletPool_SetImage(0, BULLET_IMAGE_FALLING);
    BulletPool_SetOrigin(1, (MATH16_VECTOR) { 2304, 5376 });
    M_Add(1);
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 472], 12);
    Arena_Free(&arena);
}

TEST(full_pool_skips_random_groups_without_consuming_the_ring)
{
    ARENA arena;
    M_Begin(&arena);
    BulletPool_SetPattern(BULLET_RING32);
    for (size_t i = 0; i < 10; i++) {
        M_Add(0);
    }
    BulletPool_SetPattern(BULLET_RANDOM_SPEED);
    BulletPool_SetCount(7);
    M_Add(0);
    CHECK_EQ_INT(g_Random->cursor, 255);
    BulletPool_BeginRound();
    M_Add(0);
    CHECK_EQ_INT(g_Random->cursor, 15);
    Arena_Free(&arena);
}

TEST(update_defaults_clear_only_the_five_tick_owned_spawn_settings)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    BulletPool_SetPattern(BULLET_RANDOM_SPEED);
    BulletPool_SetCount(7);
    BulletPool_SetAngle(117);
    BulletPool_SetTrail(true);
    BulletPool_SetAnimated(false);
    BulletPool_BeginUpdate();
    M_Add(0);
    CHECK_EQ_INT(g_Random->cursor, 1);
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 152], 1);
    Arena_Free(&arena);
}

TEST(offscreen_origins_reject_before_any_random_draws_or_allocations)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    BulletPool_SetPattern(BULLET_RANDOM_SPEED);
    const MATH16_VECTOR origins[] = {
        { -128, 1000 },
        { 4736, 1000 },
        { 1000, -128 },
        { 1000, 6016 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(origins); i++) {
        BulletPool_SetOrigin(0, origins[i]);
        M_Add(0);
    }
    CHECK_EQ_INT(g_Random->cursor, 255);
    M_Draw(&fixture);
    for (size_t i = 0; i < 128000; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 0);
    }
    Arena_Free(&arena);
}

TEST(transfer_pellets_take_two_random_draws_and_ignore_the_group_count)
{
    ARENA arena;
    M_Begin(&arena);
    BulletPool_SetType(BULLET_TRANSFER);
    BulletPool_SetPattern(BULLET_RANDOM_SPEED);
    BulletPool_SetCount(63);
    M_Add(0);
    CHECK_EQ_INT(g_Random->cursor, 1);
    Arena_Free(&arena);
}

TEST(clouds_draw_after_colored_sprites_and_preserve_the_three_pass_order)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    M_Add(0);
    BulletPool_SetType(BULLET_CLOUD);
    M_Add(0);
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 152], 15);
    CHECK_EQ_INT(g_Video->pages[0][168 * 640 + 144], 15);
    Arena_Free(&arena);
}

TEST(drawing_keeps_bullet_animation_and_random_state_unchanged)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    M_Add(0);
    M_Draw(&fixture);
    const uint8_t cursor = g_Random->cursor;
    for (size_t i = 0; i < 5; i++) {
        Video_Clear();
        M_Draw(&fixture);
        CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 152], 1);
    }
    CHECK_EQ_INT(g_Random->cursor, cursor);
    BulletPool_BeginRound();
    Video_Clear();
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 152], 0);
    Arena_Free(&arena);
}

TEST(partial_origin_writes_keep_the_other_players_shared_coordinates)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    BulletPool_SetPlayer(1);
    BulletPool_SetCenterX(1600);
    M_Add(0);
    BulletPool_SetCenterY(3200);
    M_Add(1);
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 428], 1);
    CHECK_EQ_INT(g_Video->pages[0][104 * 640 + 428], 6);
    Arena_Free(&arena);
}

TEST(bullet_motion_updates_animation_and_stamps_collisions)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    Combat_Init();
    Collision_Init();
    BulletPool_SetAngle(64);
    M_Add(0);
    const BULLET_INPUT input = { .check_pellet = Combat_CheckPellet };
    for (size_t i = 0; i < 8; i++) {
        Collision_Clear();
        BulletPool_Update(&input);
    }
    Video_Clear();
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][180 * 640 + 152], 1);
    CHECK_EQ_INT(g_Video->pages[0][172 * 640 + 152], 0);
    MATH16_VECTOR hit;
    CHECK(Collision_Query(0, (MATH16_VECTOR) { 2304, 5632 }, 1, 100, &hit));
    Arena_Free(&arena);
}

TEST(clouds_convert_to_pellets_before_the_fourth_cel_and_move_one_tick_later)
{
    ARENA arena;
    const FIXTURE fixture = M_Begin(&arena);
    Combat_Init();
    Collision_Init();
    BulletPool_SetType(BULLET_CLOUD);
    BulletPool_SetAngle(64);
    M_Add(0);
    const BULLET_INPUT input = { .check_pellet = Combat_CheckPellet };
    for (size_t i = 0; i < 12; i++) {
        Collision_Clear();
        BulletPool_Update(&input);
    }
    Video_Clear();
    M_Draw(&fixture);
    CHECK_EQ_INT(g_Video->pages[0][168 * 640 + 144], 0);
    MATH16_VECTOR hit;
    CHECK(!Collision_Query(0, (MATH16_VECTOR) { 2304, 5376 }, 1, 100, &hit));
    BulletPool_Update(&input);
    CHECK(Collision_Query(0, (MATH16_VECTOR) { 2304, 5408 }, 1, 100, &hit));
    Arena_Free(&arena);
}
