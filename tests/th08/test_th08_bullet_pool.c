#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_etama_setup.h"
#include "th08/anm.h"
#include "th08/bullet_pool.h"
#include "th08/game_time.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

// Skips the load of etama.anm, which EtamaSetup_Install stands in for.
static void M_Setup(void)
{
    Session_Reset();
    Session_SetStageCleared(true);
    Playfield_Reset();
    Playfield_Update();
    GameTime_Resume();
    Random_Seed(99);
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Gui, 0, sizeof(fake_Gui));
    fake_PlayerState.pos = (VEC3) { 192.0f, 400.0f, 0.0f };
    fake_PlayerState.shot_type.item_line = 128.0f;
    GfxRecorder_Start();
    Anm_Init(&g_HeapAllocator);
    EtamaSetup_Install();
    Chain_Init();
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    BulletPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    GfxRecorder_Stop();
}

static void M_Frames(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Chain_RunCalc();
    }
}

// Returns a shooter of one bullet of type 1 at 100, 100, flying at angle
// with speed.
static BULLET_SHOOTER M_Shooter(const float angle, const float speed)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.type = 1;
    shooter.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    shooter.angle1 = angle;
    shooter.speed1 = speed;
    shooter.speed2 = speed;
    shooter.columns = 1;
    shooter.rows = 1;
    shooter.aim = BULLET_AIM_FAN;
    return shooter;
}

static const BULLET *M_Fire(const BULLET_SHOOTER *const shooter)
{
    const BULLET *const bullet =
        &g_BulletPool->bullets[g_BulletPool->next_bullet];
    BulletPool_FirePattern(shooter);
    return bullet;
}

static const BULLET *M_FireStill(void)
{
    const BULLET_SHOOTER shooter = M_Shooter(0.0f, 0.0f);
    return M_Fire(&shooter);
}

static int32_t M_CountItems(void)
{
    int32_t count = 0;
    for (const ITEM *item = g_ItemPool->first; item != nullptr;
         item = item->next) {
        count++;
    }
    return count;
}

TEST(the_types_take_their_hitbox_and_size_class_from_their_sprite)
{
    M_Setup();
    static const struct {
        int32_t type;
        float size;
        uint8_t size_class;
    } m_Cases[] = {
        { 0, 4.0f, 5 },  { 1, 6.0f, 3 },  { 2, 4.0f, 4 },  { 5, 4.0f, 4 },
        { 7, 10.0f, 1 }, { 8, 5.0f, 2 },  { 9, 8.0f, 1 },  { 10, 24.0f, 0 },
        { 11, 4.0f, 4 }, { 14, 8.0f, 1 }, { 18, 5.0f, 2 },
    };
    for (size_t i = 0; i < sizeof(m_Cases) / sizeof(m_Cases[0]); i++) {
        const BULLET_SPRITES *const type =
            &g_BulletPool->types[m_Cases[i].type];
        CHECK(type->hitbox_size.x == m_Cases[i].size);
        CHECK_EQ_INT(type->size_class, m_Cases[i].size_class);
    }
    CHECK(g_BulletPool->types[21].flying.script == nullptr);
    M_Teardown();
}

TEST(a_fan_spreads_its_columns_around_angle1)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(1.0f, 2.0f);
    shooter.columns = 3;
    shooter.angle2 = 0.25f;
    BulletPool_FirePattern(&shooter);
    CHECK(g_BulletPool->bullets[0].angle == 1.0f);
    CHECK(g_BulletPool->bullets[1].angle == 0.75f);
    CHECK(g_BulletPool->bullets[2].angle == 1.25f);
    CHECK_EQ_INT(g_BulletPool->next_bullet, 3);
    M_Teardown();
}

TEST(a_ring_spaces_its_columns_and_slows_each_row)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 4.0f);
    shooter.aim = BULLET_AIM_RING;
    shooter.columns = 4;
    shooter.rows = 2;
    shooter.speed2 = 2.0f;
    BulletPool_FirePattern(&shooter);
    CHECK(g_BulletPool->bullets[0].speed == 4.0f);
    CHECK(g_BulletPool->bullets[4].speed == 3.0f);
    CHECK(fabsf(g_BulletPool->bullets[1].angle - MATH_HALF_PI) < 1e-6f);
    M_Teardown();
}

TEST(the_pattern_starts_each_bullet_at_its_first_command)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 1.0f);
    BulletPool_SetShooterCommand(
        &shooter, 0, (BULLET_COMMAND) { .flag = BULLET_FLAG_START_FAST });
    BulletPool_SetShooterCommand(
        &shooter, 1,
        (BULLET_COMMAND) { .frames = 7, .flag = BULLET_FLAG_WAIT });
    shooter.first_command = 1;
    const BULLET *const bullet = M_Fire(&shooter);
    CHECK_EQ_INT(bullet->running, BULLET_FLAG_WAIT);
    CHECK_EQ_INT(bullet->next_command, 2);
    CHECK_EQ_INT(bullet->wait.timer.current, 7);
    M_Teardown();
}

TEST(wrap_x_takes_a_bullet_from_the_left_edge_to_the_right)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(MATH_PI, 4.0f);
    shooter.pos.x = 2.0f;
    BulletPool_SetShooterCommand(
        &shooter, 0,
        (BULLET_COMMAND) { .frames = 10, .flag = BULLET_FLAG_WRAP_X });
    const BULLET *const bullet = M_Fire(&shooter);
    M_Frames(1);
    CHECK(bullet->pos.x < 0.0f);
    M_Frames(1);
    CHECK(bullet->pos.x > 370.0f && bullet->pos.x < 384.0f);
    CHECK((bullet->running & BULLET_FLAG_WRAP_X) != 0);
    M_Teardown();
}

TEST(wrap_y_stops_once_its_frames_run_out)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(MATH_HALF_PI, 0.0f);
    BulletPool_SetShooterCommand(
        &shooter, 0,
        (BULLET_COMMAND) { .frames = 2, .flag = BULLET_FLAG_WRAP_Y });
    const BULLET *const bullet = M_Fire(&shooter);
    M_Frames(2);
    CHECK((bullet->running & BULLET_FLAG_WRAP_Y) != 0);
    M_Frames(1);
    CHECK_EQ_INT(bullet->running, 0);
    M_Teardown();
}

TEST(the_fire_command_fires_a_pattern_from_the_bullet_and_fades_it)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 0.0f);
    const uint32_t bits =
        0x80000000u | (uint32_t)BULLET_AIM_RING << 24 | 2u << 16 | 3u << 8;
    BulletPool_SetShooterCommand(
        &shooter, 0,
        (BULLET_COMMAND) {
            .args = { 1.5f, 1.5f },
            .frames = (int32_t)bits,
            .count = 4,
            .flag = BULLET_FLAG_FIRE,
        });
    BulletPool_SetShooterCommand(
        &shooter, 1,
        (BULLET_COMMAND) { .frames = 1, .flag = BULLET_FLAG_FIRE });
    const BULLET *const bullet = M_Fire(&shooter);
    CHECK_EQ_INT(bullet->state, BULLET_FADING);
    CHECK_EQ_INT(bullet->next_command, 3);
    for (int32_t i = 1; i <= 4; i++) {
        CHECK_EQ_INT(g_BulletPool->bullets[i].state, BULLET_FLYING);
        CHECK_EQ_INT(g_BulletPool->bullets[i].color, 3);
        CHECK(g_BulletPool->bullets[i].speed == 1.5f);
    }
    CHECK_EQ_INT(g_BulletPool->bullets[5].state, BULLET_FREE);
    M_Teardown();
}

TEST(a_bullet_grazed_in_a_hit_area_turns_into_the_item_of_the_area)
{
    M_Setup();
    const BULLET *const bullet = M_FireStill();
    M_Frames(16);
    CHECK_EQ_INT(fake_Player.graze_count, 0);
    fake_Player.graze = PLAYER_CONTACT_CLEARED;
    fake_PlayerState.clear_item = ITEM_POINT;
    M_Frames(1);
    CHECK_EQ_INT(bullet->state, BULLET_FADING);
    CHECK_EQ_INT(M_CountItems(), 1);
    CHECK_EQ_INT(g_ItemPool->first->type, ITEM_POINT);
    CHECK_EQ_INT(g_ItemPool->first->state, ITEM_HOMING);
    M_Teardown();
}

TEST(an_area_of_two_time_orbs_drops_two_and_one_of_minus_1_none)
{
    M_Setup();
    const BULLET *const first = M_FireStill();
    const BULLET *const second = M_FireStill();
    fake_Player.hit = PLAYER_CONTACT_CLEARED;
    fake_PlayerState.clear_item = ITEM_TWO_TIME_ORBS;
    M_Frames(1);
    CHECK_EQ_INT(first->state, BULLET_FADING);
    CHECK_EQ_INT(second->state, BULLET_FADING);
    CHECK_EQ_INT(M_CountItems(), 4);
    CHECK_EQ_INT(g_ItemPool->first->type, ITEM_TIME_ORB);
    CHECK_EQ_INT(g_ItemPool->first->state, ITEM_RISING);
    fake_PlayerState.clear_item = -1;
    const BULLET *const third = M_FireStill();
    const int32_t items = M_CountItems();
    M_Frames(1);
    CHECK_EQ_INT(third->state, BULLET_FADING);
    CHECK_EQ_INT(M_CountItems(), items);
    M_Teardown();
}

TEST(a_resisting_bullet_ignores_the_hit_areas)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 0.0f);
    shooter.flags = BULLET_FLAG_RESIST_CLEAR;
    const BULLET *const bullet = M_Fire(&shooter);
    fake_Player.hit = PLAYER_CONTACT_CLEARED;
    M_Frames(1);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    CHECK_EQ_INT(M_CountItems(), 0);
    M_Teardown();
}

TEST(a_bullet_spawning_in_an_area_drops_its_item_and_flies_on)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 0.0f);
    shooter.flags = BULLET_FLAG_SPAWN_1;
    const BULLET *const bullet = M_Fire(&shooter);
    CHECK_EQ_INT(bullet->state, BULLET_SPAWNING_1);
    fake_Player.area = PLAYER_CONTACT_CLEARED;
    fake_PlayerState.clear_item = ITEM_POWER;
    M_Frames(1);
    fake_Player.area = PLAYER_CONTACT_NONE;
    CHECK_EQ_INT(M_CountItems(), 0);
    M_Frames(2);
    CHECK_EQ_INT(M_CountItems(), 1);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    M_Teardown();
}

TEST(clearing_to_items_turns_bullets_into_stars_and_area_bullets_into_theirs)
{
    M_Setup();
    const BULLET *const first = M_FireStill();
    M_FireStill();
    BulletPool_ClearAllToItems();
    CHECK_EQ_INT(first->state, BULLET_FREE);
    CHECK_EQ_INT(M_CountItems(), 2);
    CHECK_EQ_INT(g_ItemPool->first->type, ITEM_STAR);
    CHECK_EQ_INT(g_BulletPool->clear_frames, 10);
    M_Frames(10);
    const BULLET *const third = M_FireStill();
    fake_Player.area = PLAYER_CONTACT_CLEARED;
    fake_PlayerState.clear_item = ITEM_BOMB;
    BulletPool_ClearAll();
    CHECK_EQ_INT(third->state, BULLET_FREE);
    CHECK_EQ_INT(g_ItemPool->last->type, ITEM_BOMB);
    fake_Player.area = PLAYER_CONTACT_NONE;
    M_Frames(10);
    const BULLET *const fourth = M_FireStill();
    const int32_t items = M_CountItems();
    BulletPool_ClearAll();
    CHECK_EQ_INT(fourth->state, BULLET_FADING);
    CHECK_EQ_INT(M_CountItems(), items);
    M_Teardown();
}

TEST(clearing_with_a_bonus_scores_each_bullet_and_drops_stars)
{
    M_Setup();
    for (int32_t i = 0; i < 3; i++) {
        M_FireStill();
    }
    CHECK_EQ_INT(BulletPool_ClearAllWithBonus(2030, false), 6050);
    CHECK_EQ_INT(M_CountItems(), 3);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_FADING);
    M_Teardown();
}

TEST(a_circle_turns_the_bullets_in_it_into_stars)
{
    M_Setup();
    const BULLET *const near = M_FireStill();
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 0.0f);
    shooter.pos.x = 200.0f;
    const BULLET *const far = M_Fire(&shooter);
    BulletPool_ClearCircleToItems((VEC3) { 90.0f, 100.0f, 0.0f }, 20.0f);
    CHECK_EQ_INT(near->state, BULLET_FREE);
    CHECK_EQ_INT(far->state, BULLET_FLYING);
    CHECK_EQ_INT(M_CountItems(), 1);
    M_Teardown();
}

TEST(the_items_ask_for_a_clear_that_turns_the_bullets_into_stars)
{
    M_Setup();
    const BULLET *const bullet = M_FireStill();
    Session_SetPower(100.0f);
    ItemPool_Spawn(
        (VEC3) { 10.0f, 10.0f, 0.0f }, ITEM_FULL_POWER, ITEM_FALLING);
    fake_Player.collects = true;
    M_Frames(1);
    CHECK_EQ_INT(bullet->state, BULLET_FREE);
    CHECK_EQ_INT(M_CountItems(), 0);
    CHECK_EQ_INT(g_BulletPool->count, 0);
    M_Teardown();
}

TEST(the_deathbomb_freeze_holds_the_bullets_and_items)
{
    M_Setup();
    const BULLET_SHOOTER shooter = M_Shooter(0.0f, 2.0f);
    const BULLET *const bullet = M_Fire(&shooter);
    Session_SetDeathbombFreeze(true);
    M_Frames(3);
    CHECK(bullet->pos.x == 100.0f);
    Session_SetDeathbombFreeze(false);
    M_Frames(1);
    CHECK(bullet->pos.x == 102.0f);
    M_Teardown();
}

static const BULLET_ZONES m_Zones = {
    .inner_min = { 90.0f, 90.0f },
    .inner_max = { 110.0f, 110.0f },
    .outer_min = { 80.0f, 80.0f },
    .outer_max = { 120.0f, 120.0f },
    .prev_outer_min_x = 80.0f,
    .inner_half = 10.0f,
    .outer_half = 20.0f,
    .center = { 100.0f, 100.0f },
};

static const BULLET *M_FireAt(const VEC3 pos, const float angle)
{
    BULLET_SHOOTER shooter = M_Shooter(angle, 2.0f);
    shooter.pos = pos;
    return M_Fire(&shooter);
}

TEST(bounce_at_zones_reverses_and_scales_across_a_square)
{
    M_Setup();
    const BULLET *const in = M_FireAt((VEC3) { 109.0f, 100.0f, 0.0f }, MATH_PI);
    const BULLET *const out = M_FireAt((VEC3) { 121.0f, 100.0f, 0.0f }, 0.0f);
    const BULLET *const still = M_FireAt((VEC3) { 115.0f, 100.0f, 0.0f }, 0.0f);
    const float in_vx = in->velocity.x;
    const float in_angle = in->angle;
    BulletPool_BounceAtZones(&m_Zones);
    CHECK(in->pos.x == 118.0f);
    CHECK(in->velocity.x == -in_vx);
    CHECK(in->angle == Angle_AddNormalize(in_angle, MATH_PI));
    CHECK_EQ_INT(in->pattern_state, 2);
    CHECK(out->pos.x == 110.5f);
    CHECK(out->velocity.x == -2.0f);
    CHECK(still->pos.x == 115.0f);
    CHECK_EQ_INT(still->pattern_state, 0);
    BulletPool_BounceAtZones(&m_Zones);
    CHECK(in->pos.x == 118.0f);
    CHECK_EQ_INT(in->pattern_state, 1);
    M_Teardown();
}

TEST(toggle_marked_swaps_the_marked_bullets_in_and_out)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(1.0f, 2.0f);
    shooter.flags = BULLET_FLAG_MARKED;
    const BULLET *const marked = M_Fire(&shooter);
    const BULLET *const other = M_FireStill();
    const int16_t sprite = marked->sprites.flying.sprite;
    GameTime_SlowDown(0.5f);
    BulletPool_ToggleMarked(BULLET_FLAG_MARKED, 0.5f, 3.0f);
    VEC3 velocity = {};
    X87_SinCosScale(1.0f, 1.0f, &velocity.x, &velocity.y);
    CHECK_EQ_INT(marked->sprites.flying.auto_rotate, 1);
    CHECK_EQ_INT(marked->sprites.flying.sprite, sprite - 0x10);
    CHECK(!marked->harmless);
    CHECK(marked->velocity.x == velocity.x && marked->velocity.y == velocity.y);
    CHECK_EQ_INT(other->sprites.flying.auto_rotate, 0);
    BulletPool_ToggleMarked(BULLET_FLAG_MARKED, 0.5f, 3.0f);
    X87_SinCosScale(0.5f, 1.5f, &velocity.x, &velocity.y);
    CHECK_EQ_INT(marked->sprites.flying.auto_rotate, 0);
    CHECK_EQ_INT(marked->sprites.flying.sprite, sprite);
    CHECK_EQ_INT(marked->sprites.flying.blend_mode, ANM_BLEND_ADD);
    CHECK(marked->harmless);
    CHECK(marked->velocity.x == velocity.x && marked->velocity.y == velocity.y);
    Bullet_ClearFlags(marked, BULLET_FLAG_MARKED);
    CHECK_EQ_INT(marked->flags, 0);
    M_Teardown();
}

TEST(cycle_marked_fades_in_then_swaps_out_then_in)
{
    M_Setup();
    BULLET_SHOOTER shooter = M_Shooter(1.0f, 2.0f);
    shooter.flags = BULLET_FLAG_MARKED;
    const BULLET *const marked = M_Fire(&shooter);
    const ANM_VM *const vm = &marked->sprites.flying;
    const int16_t sprite = vm->sprite;
    BulletPool_CycleMarked(BULLET_FLAG_MARKED, 3.0f);
    CHECK_EQ_INT(vm->auto_rotate, 2);
    CHECK_EQ_INT(vm->color >> 24, 0);
    CHECK_EQ_INT(vm->interp_length[ANM_INTERP_ALPHA], 15);
    CHECK_EQ_INT(vm->color_to >> 24, 0xff);
    BulletPool_CycleMarked(BULLET_FLAG_MARKED, 3.0f);
    CHECK_EQ_INT(vm->auto_rotate, 1);
    CHECK_EQ_INT(vm->sprite, sprite - 0x10);
    BulletPool_CycleMarked(BULLET_FLAG_MARKED, 3.0f);
    VEC3 velocity = {};
    X87_SinCosScale(marked->angle, 3.0f, &velocity.x, &velocity.y);
    CHECK_EQ_INT(vm->auto_rotate, 0);
    CHECK_EQ_INT(vm->sprite, sprite);
    CHECK_EQ_INT(vm->color >> 24, 0);
    CHECK(marked->harmless);
    CHECK(marked->velocity.x == velocity.x && marked->velocity.y == velocity.y);
    M_Teardown();
}

TEST(slow_down_scales_the_bullets_and_end_slow_down_undoes_it)
{
    M_Setup();
    const BULLET_SHOOTER shooter = M_Shooter(0.0f, 2.0f);
    const BULLET *const bullet = M_Fire(&shooter);
    GameTime_SlowDown(0.5f);
    BulletPool_SlowDown();
    CHECK(bullet->velocity.x == 1.0f);
    const ANM_VM *const vm = &bullet->sprites.flying;
    CHECK_EQ_INT(vm->base_sprite, vm->sprite);
    BulletPool_EndSlowDown();
    CHECK(bullet->velocity.x == 2.0f);
    M_Teardown();
}
