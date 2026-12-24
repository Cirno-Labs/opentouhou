#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/fakes/fake.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "th10/anm.h"
#include "th10/bullet_pool.h"
#include "th10/data.h"
#include "th10/game_time.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_SPRITE 3
#define M_STOP 63

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static char *m_Directory;

// Registers the pool with a bullet.anm whose script 0, type 0 in color 0,
// shows a sprite of width by height and stops.
static void M_RegisterSized(
    const char *const case_name, const float width, const float height)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, width, height);
    const int32_t script = AnmBuilder_BeginScript(anm, 0);
    const uint32_t sprite = 0;
    AnmBuilder_Instr(anm, script, M_SPRITE, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, M_STOP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&builder, m_Directory, "bullet.anm");
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Anm_EffectRandomSeed(7);
    Chain_Init();
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_Item, 0, sizeof(fake_Item));
    fake_PlayerState.pos.y = 400.0f;
}

// Registers the pool with an 8 by 8 sprite.
static void M_Register(const char *const case_name)
{
    M_RegisterSized(case_name, 8.0f, 8.0f);
}

static void M_Teardown(void)
{
    BulletPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static BULLET_SHOOTER M_Shooter(const BULLET_AIM aim, const int16_t columns)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.flags = 0;
    shooter.aim = aim;
    shooter.columns = columns;
    shooter.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    return shooter;
}

static int32_t M_Count(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        count += g_BulletPool->bullets[i].state != BULLET_FREE;
    }
    return count;
}

static bool M_Near(const float a, const float b)
{
    return fabsf(a - b) < 0.0001f;
}

TEST(reset_shooter_fires_one_slowing_bullet_with_a_sound)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    CHECK_EQ_INT(shooter.columns, 1);
    CHECK_EQ_INT(shooter.rows, 1);
    CHECK(shooter.speed1 == 2.0f);
    CHECK_EQ_INT(shooter.sound, 7);
    CHECK_EQ_INT(shooter.bullet_sound, 0x18);
    CHECK_EQ_INT((int32_t)shooter.flags, 0x203);
}

TEST(a_ring_spaces_its_columns_and_slows_each_row)
{
    M_Register("th10/bullet_pool/ring");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_RING, 4);
    shooter.rows = 2;
    shooter.speed1 = 4.0f;
    shooter.speed2 = 2.0f;
    BulletPool_FirePattern(&shooter);
    CHECK_EQ_INT(M_Count(), 8);
    const BULLET *const bullets = g_BulletPool->bullets;
    CHECK(M_Near(bullets[1].angle, MATH_PI / 2.0f));
    CHECK(bullets[0].speed == 4.0f);
    CHECK(bullets[4].speed == 3.0f);
    CHECK(M_Near(bullets[0].velocity.x, 4.0f));
    CHECK_EQ_INT(bullets[0].state, BULLET_FLYING);
    CHECK(bullets[0].pos.z == 0.1f);
    M_Teardown();
}

TEST(a_fan_at_the_player_aims_its_middle_column)
{
    M_Register("th10/bullet_pool/fan");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN_AT_PLAYER, 3);
    shooter.angle2 = 0.5f;
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullets = g_BulletPool->bullets;
    CHECK(M_Near(bullets[0].angle, MATH_PI / 2.0f));
    CHECK(M_Near(bullets[1].angle, MATH_PI / 2.0f - 0.5f));
    CHECK(M_Near(bullets[2].angle, MATH_PI / 2.0f + 0.5f));
    M_Teardown();
}

TEST(bullets_move_and_leave_the_play_area)
{
    M_Register("th10/bullet_pool/leave");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    shooter.angle1 = -MATH_PI / 2.0f;
    shooter.speed1 = 10.0f;
    BulletPool_FirePattern(&shooter);
    Chain_RunCalc();
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    CHECK(M_Near(bullet->pos.y, 90.0f));
    CHECK_EQ_INT(g_BulletPool->count, 1);
    CHECK(g_BulletPool->layers[5] == bullet);
    for (int32_t i = 0; i < 16; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_Count(), 0);
    M_Teardown();
}

TEST(a_wide_bullet_leaves_the_side_by_its_width)
{
    M_RegisterSized("th10/bullet_pool/leave_wide", 32.0f, 8.0f);
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    shooter.angle1 = MATH_PI;
    shooter.speed1 = 10.0f;
    BulletPool_FirePattern(&shooter);
    for (int32_t i = 0; i < 20; i++) {
        Chain_RunCalc();
    }
    CHECK(M_Near(g_BulletPool->bullets[0].pos.x, -200.0f));
    CHECK_EQ_INT(M_Count(), 1);
    Chain_RunCalc();
    CHECK_EQ_INT(M_Count(), 0);
    M_Teardown();
}

TEST(a_spawning_bullet_starts_four_frames_back_at_half_speed)
{
    M_Register("th10/bullet_pool/spawning");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    shooter.flags = BULLET_FLAG_SPAWN_1;
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    CHECK_EQ_INT(bullet->state, BULLET_SPAWNING);
    CHECK(M_Near(bullet->pos.x, -8.0f));
    Chain_RunCalc();
    CHECK(M_Near(bullet->pos.x, -7.0f));
    M_Teardown();
}

TEST(a_hit_cancels_and_a_graze_counts_once)
{
    M_Register("th10/bullet_pool/contact");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    fake_Player.contact = PLAYER_CONTACT_GRAZE;
    Chain_RunCalc();
    CHECK(bullet->grazed);
    CHECK_EQ_INT(bullet->state, BULLET_FLYING);
    fake_Player.contact = PLAYER_CONTACT_HIT;
    Chain_RunCalc();
    CHECK_EQ_INT(bullet->state, BULLET_CANCELLED);
    M_Teardown();
}

TEST(commands_wait_then_accelerate)
{
    M_Register("th10/bullet_pool/commands");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    shooter.speed1 = 0.0f;
    shooter.commands[0] = (BULLET_COMMAND) {
        .flag = BULLET_FLAG_WAIT,
        .frames = 2,
    };
    shooter.commands[1] = (BULLET_COMMAND) {
        .flag = BULLET_FLAG_ACCELERATE,
        .args = { 1.0f, 0.0f },
        .frames = 1,
    };
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    CHECK_EQ_INT((int32_t)bullet->running, BULLET_FLAG_WAIT);
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK(bullet->velocity.x == 0.0f);
    CHECK_EQ_INT(bullet->next_command, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(bullet->next_command, 2);
    CHECK(M_Near(bullet->velocity.x, 1.0f));
    Chain_RunCalc();
    CHECK(M_Near(bullet->velocity.x, 1.0f));
    CHECK_EQ_INT((int32_t)bullet->running, 0);
    M_Teardown();
}

TEST(jump_and_nop_go_on_at_once)
{
    M_Register("th10/bullet_pool/jump");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    shooter.commands[0] = (BULLET_COMMAND) {
        .flag = BULLET_FLAG_JUMP,
        .frames = 2,
    };
    shooter.commands[2] = (BULLET_COMMAND) { .flag = BULLET_FLAG_NOP };
    shooter.commands[3] = (BULLET_COMMAND) {
        .flag = BULLET_FLAG_COUNTDOWN,
        .frames = 5,
    };
    BulletPool_FirePattern(&shooter);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    CHECK_EQ_INT(bullet->next_command, 4);
    CHECK_EQ_INT(bullet->countdown, 5);
    M_Teardown();
}

TEST(clear_circle_cancels_what_it_touches_and_drops_items)
{
    M_Register("th10/bullet_pool/clear_circle");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    BulletPool_FirePattern(&shooter);
    shooter.pos.x = 100.0f;
    BulletPool_FirePattern(&shooter);
    BulletPool_ClearCircleToItems((VEC3) { 0.0f, 100.0f, 0.0f }, 10.0f);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_FLYING);
    CHECK_EQ_INT(fake_Item.spawn_count, 1);
    CHECK_EQ_INT(fake_Item.last_type, ITEM_CANCEL);
    M_Teardown();
}

TEST(clear_all_cancels_every_bullet_without_items)
{
    M_Register("th10/bullet_pool/clear_all");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    BulletPool_FirePattern(&shooter);
    shooter.commands[0] = (BULLET_COMMAND) {
        .flag = BULLET_FLAG_COUNTDOWN,
        .frames = 5,
    };
    BulletPool_FirePattern(&shooter);
    BulletPool_ClearAll();
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_CANCELLED);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    M_Teardown();
}

TEST(a_respawn_s_clear_spares_the_bullets_whose_countdown_runs)
{
    M_Register("th10/bullet_pool/clear_all_countdown");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    BulletPool_FirePattern(&shooter);
    shooter.commands[0] = (BULLET_COMMAND) {
        .flag = BULLET_FLAG_COUNTDOWN,
        .frames = 5,
    };
    BulletPool_FirePattern(&shooter);
    BulletPool_ClearAllButCountdown();
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_FLYING);
    M_Teardown();
}

TEST(a_bullet_keeps_the_countdown_of_its_slot_s_last_bullet)
{
    M_Register("th10/bullet_pool/countdown_left_in_slot");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    shooter.commands[0] = (BULLET_COMMAND) {
        .flag = BULLET_FLAG_COUNTDOWN,
        .frames = 5,
    };
    BulletPool_FirePattern(&shooter);
    BulletPool_SetClearRect(
        (VEC3) { 0.0f, 100.0f, 0.0f }, (VEC3) { 20.0f, 20.0f, 0.0f });
    BulletPool_ClearRect();
    Chain_RunCalc();
    CHECK_EQ_INT(M_Count(), 0);
    // Fills slots 1 on, then slot 0 again.
    BULLET_SHOOTER plain = M_Shooter(BULLET_AIM_FAN, BULLET_COUNT);
    BulletPool_FirePattern(&plain);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->bullets[1].countdown, 0);
    CHECK_EQ_INT(g_BulletPool->bullets[0].countdown, 5);
    BulletPool_ClearAllButCountdown();
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_FLYING);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_CANCELLED);
    M_Teardown();
}

TEST(clear_circle_cancels_what_it_touches_without_items)
{
    M_Register("th10/bullet_pool/clear_circle_plain");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    BulletPool_FirePattern(&shooter);
    BulletPool_ClearCircle((VEC3) { 0.0f, 100.0f, 0.0f }, 10.0f);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    M_Teardown();
}

TEST(a_bomb_s_clear_spares_the_bullets_whose_countdown_runs)
{
    M_Register("th10/bullet_pool/clear_circle_countdown");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    BulletPool_FirePattern(&shooter);
    shooter.commands[0] = (BULLET_COMMAND) {
        .flag = BULLET_FLAG_COUNTDOWN,
        .frames = 5,
    };
    BulletPool_FirePattern(&shooter);
    BulletPool_ClearCircleButCountdown(
        (VEC3) { 0.0f, 100.0f, 0.0f }, 10.0f, true);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    CHECK_EQ_INT(g_BulletPool->bullets[1].state, BULLET_FLYING);
    CHECK_EQ_INT(fake_Item.spawn_count, 1);
    M_Teardown();
}

TEST(clear_rect_frees_the_bullets_inside_at_the_next_update)
{
    M_Register("th10/bullet_pool/clear_rect");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 1);
    BulletPool_FirePattern(&shooter);
    BulletPool_SetClearRect(
        (VEC3) { 0.0f, 100.0f, 0.0f }, (VEC3) { 20.0f, 20.0f, 0.0f });
    BulletPool_ClearRectToItems();
    CHECK_EQ_INT(fake_Item.spawn_count, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(M_Count(), 0);
    M_Teardown();
}

TEST(a_reset_frees_the_bullets_and_removes_the_bullet_anm_effects)
{
    M_Register("th10/bullet_pool/reset");
    BULLET_SHOOTER shooter = M_Shooter(BULLET_AIM_FAN, 2);
    BulletPool_FirePattern(&shooter);
    const ANM_ID effect =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, 0, 0);
    Anm_UpdatePrimary();
    CHECK_EQ_INT(M_Count(), 2);
    CHECK(Anm_Find(effect) != nullptr);
    BulletPool_Reset();
    CHECK_EQ_INT(M_Count(), 0);
    CHECK(g_BulletPool->next_free == &g_BulletPool->bullets[0]);
    CHECK_EQ_INT(fake_Item.spawn_count, 0);
    Anm_UpdatePrimary();
    CHECK(Anm_Find(effect) == nullptr);
    M_Teardown();
}
