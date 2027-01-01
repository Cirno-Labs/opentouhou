#include "tests/test.h"
#include "tests/th11/fakes/fake.h"
#include "tests/th11/th11_enemy_setup.h"
#include "th11/bullet_pool.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/pool.h"
#include "th11/item_pool.h"
#include "th11/session.h"

#include "core/math/x87.h"

#include <stdint.h>

static void M_SetRank(const int32_t rank)
{
    Session_AddRank(rank - g_Session->rank);
}

static int32_t M_Live(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        count += g_BulletPool->bullets[i].state != BULLET_FREE;
    }
    return count;
}

static int32_t M_Uncancelled(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET_STATE state = g_BulletPool->bullets[i].state;
        count += state == BULLET_FLYING || state == BULLET_SPAWNING;
    }
    return count;
}

static const BULLET *M_First(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (g_BulletPool->bullets[i].state != BULLET_FREE) {
            return &g_BulletPool->bullets[i];
        }
    }
    return nullptr;
}

static void M_Pair(ENEMY *const enemy, const int16_t opcode, float a, float b)
{
    ECL_ARG args[] = { { .i = 1 }, { .f = a }, { .f = b } };
    EnemySetup_Exec(enemy, opcode, args, 3, 0);
}

static void M_Ints(
    ENEMY *const enemy, const int16_t opcode, int32_t a, int32_t b)
{
    ECL_ARG args[] = { { .i = 1 }, { .i = a }, { .i = b } };
    EnemySetup_Exec(enemy, opcode, args, 3, 0);
}

// Sets up shooter 1 of enemy to fire count bullets of type 1 at angle 0.
static void M_Shooter(ENEMY *const enemy, const int32_t count)
{
    EnemySetup_Int(enemy, ECL_OP_RESET_SHOOTER, 1);
    M_Ints(enemy, ECL_OP_SET_SHOT_TYPE, 1, 2);
    M_Ints(enemy, ECL_OP_SET_SHOT_COUNT, count, 1);
    M_Pair(enemy, ECL_OP_SET_SHOT_SPEED, 3.0f, 1.0f);
}

TEST(spawn_and_reset_give_the_shooters_their_defaults)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    CHECK_EQ_INT(actor->shooters[0].bullet_sound, -1);
    CHECK_EQ_INT(actor->shooters[7].bullet_sound, -1);
    M_Pair(actor, ECL_OP_SET_SHOT_OFFSET, 4.0f, 5.0f);
    M_Pair(actor, ECL_OP_SET_SHOT_ORIGIN, 6.0f, 7.0f);
    CHECK(actor->shot_origin_set[1]);
    EnemySetup_Int(actor, ECL_OP_RESET_SHOOTER, 1);
    const BULLET_SHOOTER *const shooter = &actor->shooters[1];
    CHECK_EQ_INT(shooter->columns, 1);
    CHECK_EQ_INT(shooter->rows, 1);
    EnemySetup_CheckFloat(shooter->speed1, 2.0f);
    CHECK_EQ_INT(shooter->sound, 7);
    CHECK_EQ_INT(shooter->bullet_sound, 0x18);
    CHECK_EQ_INT(shooter->flags, 0x83);
    EnemySetup_CheckFloat(actor->shot_offsets[1].x, 0.0f);
    EnemySetup_CheckFloat(actor->shot_origins[1].y, 0.0f);
    CHECK(!actor->shot_origin_set[1]);
    EnemySetup_End();
}

TEST(fire_spawns_the_pattern_at_the_enemy_plus_its_offset)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->final.pos = (VEC3) { 10.0f, 20.0f, 0.5f };
    M_Shooter(actor, 3);
    M_Pair(actor, ECL_OP_SET_SHOT_OFFSET, 4.0f, -5.0f);
    EnemySetup_Int(actor, ECL_OP_FIRE, 1);
    CHECK_EQ_INT(M_Live(), 3);
    const BULLET_SHOOTER *const shooter = &actor->shooters[1];
    EnemySetup_CheckFloat(shooter->pos.x, 14.0f);
    EnemySetup_CheckFloat(shooter->pos.y, 15.0f);
    EnemySetup_CheckFloat(shooter->pos.z, 0.5f);
    const BULLET *const bullet = M_First();
    CHECK(bullet != nullptr);
    if (bullet != nullptr) {
        CHECK_EQ_INT(bullet->type, 1);
        CHECK_EQ_INT(bullet->color, 2);
    }
    EnemySetup_End();
}

TEST(an_origin_replaces_the_enemy_until_its_x_is_below_minus_990)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    actor->final.pos = (VEC3) { 10.0f, 20.0f, 0.5f };
    M_Shooter(actor, 1);
    M_Pair(actor, ECL_OP_SET_SHOT_OFFSET, 4.0f, 5.0f);
    M_Pair(actor, ECL_OP_SET_SHOT_ORIGIN, 100.0f, 50.0f);
    EnemySetup_Int(actor, ECL_OP_FIRE, 1);
    EnemySetup_CheckFloat(actor->shooters[1].pos.x, 104.0f);
    EnemySetup_CheckFloat(actor->shooters[1].pos.y, 55.0f);
    EnemySetup_CheckFloat(actor->shooters[1].pos.z, 0.0f);
    M_Pair(actor, ECL_OP_SET_SHOT_ORIGIN, -990.0f, 0.0f);
    CHECK(actor->shot_origin_set[1]);
    M_Pair(actor, ECL_OP_SET_SHOT_ORIGIN, -991.0f, 0.0f);
    CHECK(!actor->shot_origin_set[1]);
    EnemySetup_Int(actor, ECL_OP_FIRE, 1);
    EnemySetup_CheckFloat(actor->shooters[1].pos.x, 14.0f);
    EnemySetup_End();
}

TEST(fire_skips_bullets_inside_the_shoot_range_and_resets_it)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    fake_PlayerState.movement.pos = (VEC3) { 0.0f, 0.0f, 0.0f };
    actor->final.pos = (VEC3) { 0.0f, 10.0f, 0.0f };
    actor->shot_range_squared = 400.0f;
    M_Shooter(actor, 2);
    EnemySetup_Int(actor, ECL_OP_FIRE, 1);
    CHECK_EQ_INT(M_Live(), 0);
    EnemySetup_CheckFloat(g_BulletPool->spawn_distance_squared, 0.0f);
    actor->final.pos = (VEC3) { 0.0f, 30.0f, 0.0f };
    EnemySetup_Int(actor, ECL_OP_FIRE, 1);
    CHECK_EQ_INT(M_Live(), 2);
    EnemySetup_End();
}

TEST(setters_fill_the_shooter_fields)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    EnemySetup_Int(actor, ECL_OP_RESET_SHOOTER, 1);
    M_Pair(actor, ECL_OP_SET_SHOT_ANGLE, 0.5f, 0.25f);
    M_Ints(actor, ECL_OP_SET_SHOT_SOUND, 3, 4);
    ECL_ARG aim[] = { { .i = 1 }, { .i = 0x10003 } };
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_AIM, aim, 2, 0);
    ECL_ARG distance[] = { { .i = 1 }, { .f = 12.0f } };
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_SPAWN_DISTANCE, distance, 2, 0);
    ECL_ARG command[] = {
        { .i = 1 },  { .i = 2 }, { .i = 1 },    { .i = 4 },
        { .i = 30 }, { .i = 5 }, { .f = 1.5f }, { .f = -2.0f },
    };
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_COMMAND, command, 8, 0);
    const BULLET_SHOOTER *const shooter = &actor->shooters[1];
    EnemySetup_CheckFloat(shooter->angle1, 0.5f);
    EnemySetup_CheckFloat(shooter->angle2, 0.25f);
    CHECK_EQ_INT(shooter->sound, 3);
    CHECK_EQ_INT(shooter->bullet_sound, 4);
    CHECK_EQ_INT(shooter->aim, 3);
    EnemySetup_CheckFloat(shooter->spawn_distance, 12.0f);
    const BULLET_COMMAND *const slot = &shooter->commands[2];
    CHECK_EQ_INT(slot->concurrent, 1);
    CHECK_EQ_INT(slot->flag, 4);
    CHECK_EQ_INT(slot->frames, 30);
    CHECK_EQ_INT(slot->count, 5);
    EnemySetup_CheckFloat(slot->args[0], 1.5f);
    EnemySetup_CheckFloat(slot->args[1], -2.0f);
    ECL_ARG copy[] = { { .i = 6 }, { .i = 1 } };
    EnemySetup_Exec(actor, ECL_OP_COPY_SHOOTER, copy, 2, 0);
    CHECK_EQ_INT(actor->shooters[6].commands[2].frames, 30);
    CHECK_EQ_INT(actor->shooters[6].sound, 3);
    EnemySetup_End();
}

TEST(polar_offset_scales_the_x87_sine_and_cosine)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    M_Pair(actor, ECL_OP_SET_SHOT_OFFSET_POLAR, 0.75f, 20.0f);
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(0.75f, 20.0f, &x, &y);
    EnemySetup_CheckFloat(actor->shot_offsets[1].x, x);
    EnemySetup_CheckFloat(actor->shot_offsets[1].y, y);
    EnemySetup_End();
}

TEST(difficulty_picks_the_speed_and_count_operands_up_to_lunatic)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ECL_ARG speeds[9] = { { .i = 1 } };
    ECL_ARG counts[9] = { { .i = 1 } };
    for (int32_t i = 1; i < 9; i++) {
        speeds[i].f = (float)i;
        counts[i].i = 0x10000 + i;
    }
    Session_SetDifficulty(2);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_SPEED_BY_DIFFICULTY, speeds, 9, 0);
    EnemySetup_CheckFloat(actor->shooters[1].speed1, 3.0f);
    EnemySetup_CheckFloat(actor->shooters[1].speed2, 7.0f);
    Session_SetDifficulty(4);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_COUNT_BY_DIFFICULTY, counts, 9, 0);
    CHECK_EQ_INT(actor->shooters[1].columns, 4);
    CHECK_EQ_INT(actor->shooters[1].rows, 8);
    EnemySetup_End();
}

TEST(rank_picks_the_speed_and_count_pairs)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    ECL_ARG speeds[11] = { { .i = 1 } };
    ECL_ARG counts[11] = { { .i = 1 } };
    for (int32_t i = 1; i < 11; i++) {
        speeds[i].f = (float)i;
        counts[i].i = i;
    }
    const BULLET_SHOOTER *const shooter = &actor->shooters[1];
    M_SetRank(512);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_SPEED_BY_RANK_3, speeds, 7, 0);
    EnemySetup_CheckFloat(shooter->speed1, 5.0f);
    M_SetRank(-512);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_COUNT_BY_RANK_3, counts, 7, 0);
    CHECK_EQ_INT(shooter->columns, 3);
    CHECK_EQ_INT(shooter->rows, 4);
    M_SetRank(-513);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_SPEED_BY_RANK_3, speeds, 7, 0);
    EnemySetup_CheckFloat(shooter->speed2, 2.0f);
    M_SetRank(600);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_SPEED_BY_RANK_5, speeds, 11, 0);
    EnemySetup_CheckFloat(shooter->speed1, 9.0f);
    EnemySetup_CheckFloat(shooter->speed2, 10.0f);
    M_SetRank(-200);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_COUNT_BY_RANK_5, counts, 11, 0);
    CHECK_EQ_INT(shooter->columns, 5);
    M_SetRank(-600);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_COUNT_BY_RANK_5, counts, 11, 0);
    CHECK_EQ_INT(shooter->columns, 3);
    M_SetRank(-601);
    EnemySetup_Exec(actor, ECL_OP_SET_SHOT_SPEED_BY_RANK_5, speeds, 11, 0);
    EnemySetup_CheckFloat(shooter->speed1, 1.0f);
    EnemySetup_End();
}

TEST(rank_lerps_speeds_in_double_and_counts_in_wrapping_integers)
{
    EnemySetup_Begin();
    ENEMY *const actor = EnemySetup_Spawn();
    const BULLET_SHOOTER *const shooter = &actor->shooters[1];
    M_SetRank(0);
    ECL_ARG speeds[] = {
        { .i = 1 }, { .f = 1.0f }, { .f = 2.0f }, { .f = 3.0f }, { .f = 6.0f },
    };
    EnemySetup_Exec(actor, ECL_OP_LERP_SHOT_SPEED_BY_RANK, speeds, 5, 0);
    EnemySetup_CheckFloat(shooter->speed1, 2.0f);
    EnemySetup_CheckFloat(shooter->speed2, 4.0f);
    // Each step rounds to float, which differs from one rounding in double.
    M_SetRank(100);
    ECL_ARG uneven[] = {
        { .i = 1 }, { .f = 0.3f }, { .f = 1.7f }, { .f = 2.9f }, { .f = 4.3f },
    };
    EnemySetup_Exec(actor, ECL_OP_LERP_SHOT_SPEED_BY_RANK, uneven, 5, 0);
    EnemySetup_CheckFloat(shooter->speed1, 0x1.ba199cp+0f);
    EnemySetup_CheckFloat(shooter->speed2, 0x1.904p+1f);
    M_SetRank(1024);
    ECL_ARG counts[] = {
        { .i = 1 }, { .i = 0 }, { .i = 0 }, { .i = INT32_MAX }, { .i = 4 },
    };
    EnemySetup_Exec(actor, ECL_OP_LERP_SHOT_COUNT_BY_RANK, counts, 5, 0);
    CHECK_EQ_INT(shooter->columns, -1);
    CHECK_EQ_INT(shooter->rows, 4);
    EnemySetup_End();
}

static int32_t M_CancelItems(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
        const ITEM *const item = &g_ItemPool->cancel_items[i];
        count += item->state != ITEM_FREE && item->type == ITEM_CANCEL;
    }
    return count;
}

TEST(radius_clears_take_life_from_the_cancellable_enemies_around)
{
    const int16_t clears[] = {
        ECL_OP_CLEAR_RADIUS_TO_ITEMS,
        ECL_OP_CLEAR_RADIUS,
        ECL_OP_CLEAR_RADIUS_TO_ITEMS_BUT_COUNTDOWN,
        ECL_OP_CLEAR_RADIUS_BUT_COUNTDOWN,
    };
    const bool items[] = { true, false, true, false };
    for (int32_t i = 0; i < 4; i++) {
        EnemySetup_Begin();
        ENEMY *const actor = EnemySetup_Spawn();
        ENEMY *const near = EnemySetup_Spawn();
        ENEMY *const far = EnemySetup_Spawn();
        actor->final.pos = (VEC3) { 0.0f, 300.0f, 0.0f };
        near->final.pos = (VEC3) { 60.0f, 300.0f, 0.0f };
        far->final.pos = (VEC3) { 70.0f, 300.0f, 0.0f };
        near->flags |= ENEMY_FLAG_CANCELLABLE;
        far->flags |= ENEMY_FLAG_CANCELLABLE;
        near->life = 100000;
        far->life = 100000;
        const int32_t before = M_CancelItems();
        ECL_ARG radius[] = { { .f = 50.0f } };
        EnemySetup_Exec(actor, clears[i], radius, 1, 0);
        CHECK_EQ_INT(near->life, 1);
        CHECK_EQ_INT(far->life, 100000);
        CHECK_EQ_INT(M_CancelItems(), before + (items[i] ? 1 : 0));
        EnemySetup_End();
    }
}

TEST(radius_clears_free_the_bullets_around_the_enemy)
{
    const int16_t clears[] = {
        ECL_OP_CLEAR_RADIUS_TO_ITEMS,
        ECL_OP_CLEAR_RADIUS,
        ECL_OP_CLEAR_RADIUS_TO_ITEMS_BUT_COUNTDOWN,
        ECL_OP_CLEAR_RADIUS_BUT_COUNTDOWN,
    };
    for (int32_t i = 0; i < 4; i++) {
        EnemySetup_Begin();
        ENEMY *const actor = EnemySetup_Spawn();
        actor->final.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
        M_Shooter(actor, 1);
        EnemySetup_Int(actor, ECL_OP_FIRE, 1);
        CHECK_EQ_INT(M_Live(), 1);
        actor->final.pos = (VEC3) { 0.0f, 300.0f, 0.0f };
        ECL_ARG radius[] = { { .f = 50.0f } };
        EnemySetup_Exec(actor, clears[i], radius, 1, 0);
        CHECK_EQ_INT(M_Uncancelled(), 1);
        actor->final.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
        EnemySetup_Exec(actor, clears[i], radius, 1, 0);
        CHECK_EQ_INT(M_Uncancelled(), 0);
        EnemySetup_End();
    }
}
