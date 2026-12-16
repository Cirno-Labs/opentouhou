#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/enemy/ecl/vm.h"
#include "th08/game_time.h"
#include "th08/session.h"

#include "core/base/allocator.h"
#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/timer.h"

#include <math.h>
#include <string.h>

static ENEMY m_Enemy;
static ENEMY m_Followers[3];
static ECL_INSTR m_Instr;

static void M_SetUp(void)
{
    Session_Reset();
    GameTime_Resume();
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    memset(m_Followers, 0, sizeof(m_Followers));
    memset(&m_Instr, 0, sizeof(m_Instr));
    m_Enemy.script.current = &m_Enemy.script.state;
    for (int32_t i = 0; i < 3; i++) {
        m_Followers[i].script.current = &m_Followers[i].script.state;
    }
    memset(&fake_Bullet, 0, sizeof(fake_Bullet));
    memset(&fake_BulletPoolState, 0, sizeof(fake_BulletPoolState));
    memset(&fake_Effect, 0, sizeof(fake_Effect));
    memset(&fake_Enemy, 0, sizeof(fake_Enemy));
    memset(&fake_Item, 0, sizeof(fake_Item));
    memset(&fake_Player, 0, sizeof(fake_Player));
    memset(&fake_ScreenEffect, 0, sizeof(fake_ScreenEffect));
    memset(&fake_Stage, 0, sizeof(fake_Stage));
}

// Returns the interrupt sent to spell background i.
static int32_t M_Interrupt(const int32_t i)
{
    return fake_Stage.state.spell_background.sprites[i].pending_interrupt;
}

static ECL_VARS *M_Vars(ENEMY *const enemy)
{
    return &enemy->script.current->vars;
}

// Runs pattern function func on m_Enemy, with arg in word 1 of the
// instruction that selected it.
static void M_Run(const ECL_FUNC func, const int32_t arg)
{
    m_Instr.args[0].i = func;
    m_Instr.args[1].i = arg;
    g_EnemyEclPatterns[func].run(&m_Enemy, &m_Instr);
}

// Links m_Enemy to lead the count followers of m_Followers.
static void M_Lead(const int32_t count)
{
    ENEMY *prev = &m_Enemy;
    for (int32_t i = 0; i < count; i++) {
        prev->followers.next = &m_Followers[i];
        m_Followers[i].followers.prev = prev;
        m_Followers[i].followers.leader = &m_Enemy;
        prev = &m_Followers[i];
    }
}

static BULLET *M_Bullet(const int32_t index, const VEC3 pos)
{
    BULLET *const bullet = &fake_BulletPoolState.bullets[index];
    bullet->state = BULLET_FLYING;
    bullet->pos = pos;
    return bullet;
}

TEST(every_pattern_function_is_ported)
{
    for (int32_t i = 0; i < ECL_FUNC_COUNT; i++) {
        CHECK(g_EnemyEclPatterns[i].run != nullptr);
    }
}

TEST(set_ring_takes_ints_0_and_floats_0)
{
    M_SetUp();
    M_Vars(&m_Enemy)->ints[0] = 0x80;
    M_Vars(&m_Enemy)->floats[0] = 48.0f;
    M_Run(ECL_FUNC_SET_RING, 0);
    CHECK_EQ_INT(g_AsciiText->ring_alpha, 0x80);
    CHECK(g_AsciiText->ring_radius == 48.0f);
    Ascii_SetRing(0, 0.0f);
}

TEST(screen_functions_flash_and_shake)
{
    M_SetUp();
    M_Run(ECL_FUNC_FLASH, 0);
    CHECK_EQ_INT(fake_ScreenEffect.flash_duration, 60);
    CHECK_EQ_INT(fake_ScreenEffect.flash_flashes, 1);
    CHECK(fake_ScreenEffect.flash_color == COLOR_WHITE);
    M_Run(ECL_FUNC_FLASH_LONG, 0);
    CHECK_EQ_INT(fake_ScreenEffect.flash_duration, 180);
    M_Run(ECL_FUNC_FLASH_AND_SHAKE, 0);
    CHECK_EQ_INT(fake_ScreenEffect.flash_duration, 30);
    CHECK_EQ_INT(fake_ScreenEffect.flash_flashes, 5);
    CHECK(fake_ScreenEffect.flash_color == COLOR_ARGB(0x40, 0xff, 0xff, 0xff));
    const int32_t ramp[4] = { 4, 120, 190, 60 };
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(fake_ScreenEffect.shake_ramp[i], ramp[i]);
    }
    M_Run(ECL_FUNC_SHAKE, 0);
    for (int32_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(fake_ScreenEffect.shake_ramp[i], i == 0 ? 16 : 20);
    }
    CHECK_EQ_INT(fake_ScreenEffect.flash_count, 3);
    CHECK_EQ_INT(fake_ScreenEffect.shake_ramp_count, 2);
    M_Run(ECL_FUNC_SET_EFFECT_HOLD, 7);
    CHECK_EQ_INT(fake_ScreenEffect.stop_frames, 7);
}

TEST(bounce_off_sides_turns_at_the_edges_and_falls)
{
    M_SetUp();
    M_Vars(&m_Enemy)->floats[6] = 0.5f;
    M_Vars(&m_Enemy)->floats[7] = 2.0f;
    m_Enemy.move.pos = (VEC3) { 384.0f, 100.0f, 0.0f };
    m_Enemy.move.velocity = (VEC3) { 1.0f, 3.0f, 0.0f };
    M_Run(ECL_FUNC_BOUNCE_OFF_SIDES, 0);
    CHECK(m_Enemy.move.velocity.x == -1.0f);
    CHECK(m_Enemy.move.velocity.y == 3.0f);
    CHECK(m_Enemy.move.angle == X87_Atan2(3.0f, -1.0f));
    m_Enemy.move.pos = (VEC3) { 100.0f, -65.0f, 0.0f };
    m_Enemy.move.velocity = (VEC3) { 1.0f, 1.0f, 0.0f };
    M_Run(ECL_FUNC_BOUNCE_OFF_SIDES, 0);
    CHECK(m_Enemy.move.velocity.y == -1.5f);
    m_Enemy.flags.stays_off_screen = true;
    m_Enemy.move.pos = (VEC3) { 100.0f, 480.0f, 0.0f };
    m_Enemy.move.velocity = (VEC3) { 1.0f, 3.0f, 0.0f };
    m_Enemy.move.angle = 9.0f;
    M_Run(ECL_FUNC_BOUNCE_OFF_SIDES, 0);
    CHECK(!m_Enemy.flags.stays_off_screen);
    CHECK(m_Enemy.move.angle == 9.0f);
}

TEST(twin_effects_start_in_slots_9_and_10_draw_a_band_and_end_there)
{
    const ECL_FUNC funcs[3] = {
        ECL_FUNC_START_TWIN_EFFECTS_A,
        ECL_FUNC_START_TWIN_EFFECTS_B,
        ECL_FUNC_START_TWIN_EFFECTS_C,
    };
    const EFFECT_TYPE types[3] = { 0x38, 0x3a, 0x41 };
    // Starts the second effect's script, which no file holds here.
    Anm_Init(&g_HeapAllocator);
    for (int32_t i = 0; i < 3; i++) {
        M_SetUp();
        m_Enemy.move.pos = (VEC3) { 10.0f, 20.0f, 0.0f };
        M_Run(funcs[i], 0);
        for (int32_t slot = 9; slot <= 10; slot++) {
            CHECK_EQ_INT(fake_Effect.reserved_types[slot], types[i]);
            CHECK(fake_Effect.reserved[slot].active);
            CHECK(fake_Effect.reserved[slot].pos.y == 20.0f);
        }
        CHECK(fake_Stage.state.spell_background.draw != nullptr);
    }
    fake_Stage.state.spell_background.offset = 4;
    fake_Stage.state.spell_background.count = 6;
    M_Run(ECL_FUNC_END_TWIN_EFFECTS, 0);
    CHECK(!fake_Effect.reserved[9].active);
    CHECK(!fake_Effect.reserved[10].active);
    CHECK_EQ_INT(fake_Stage.state.spell_background.offset, 4);
    CHECK_EQ_INT(fake_Stage.state.spell_background.count, 2);
    CHECK(fake_Stage.state.spell_background.draw != nullptr);
    Anm_Shutdown();
}

TEST(bounce_bullets_pick_their_zones)
{
    M_SetUp();
    M_Run(ECL_FUNC_BOUNCE_BULLETS, 0);
    CHECK(fake_Bullet.bounce_zones->inner_half == 67.882256f);
    CHECK(fake_Bullet.bounce_zones->center.y == 208.0f);
    M_Run(ECL_FUNC_BOUNCE_BULLETS_2, 0);
    CHECK(fake_Bullet.bounce_zones->outer_half == 158.39194f);
    M_Run(ECL_FUNC_BOUNCE_BULLETS_3, 0);
    CHECK(fake_Bullet.bounce_zones->outer_half == 224.0f);
    CHECK(fake_Bullet.bounce_zones->prev_outer_min_x == -31.100006f);
    CHECK(fake_Bullet.bounce_zones->center.y == 224.0f);
    CHECK_EQ_INT(fake_Bullet.bounce_count, 3);
}

TEST(keep_formation_numbers_the_followers_and_pulls_the_angle)
{
    M_SetUp();
    M_Lead(3);
    // m_Enemy follows itself: its leader is the formation's.
    m_Enemy.followers.leader = &m_Enemy;
    M_Vars(&m_Enemy)->ints2[2] = 5;
    M_Vars(&m_Followers[0])->ints2[2] = 5;
    M_Vars(&m_Followers[1])->ints2[2] = 6;
    M_Vars(&m_Followers[2])->ints2[2] = 5;
    M_Vars(&m_Enemy)->ints2[1] = 1;
    M_Vars(&m_Enemy)->ints[6] = 3;
    m_Followers[0].move.circle.angle = 0.5f;
    m_Followers[0].move.circle.angular_velocity = 0.25f;
    M_Vars(&m_Followers[0])->ints[7] = 0;
    m_Enemy.move.circle.angle = 0.0f;
    m_Enemy.move.circle.angular_velocity = 0.0f;
    M_Run(ECL_FUNC_KEEP_FORMATION, 0);
    CHECK_EQ_INT(M_Vars(&m_Followers[0])->ints2[1], 0);
    CHECK_EQ_INT(M_Vars(&m_Followers[2])->ints2[1], 1);
    CHECK_EQ_INT(M_Vars(&m_Followers[1])->ints2[1], 0);
    CHECK_EQ_INT(M_Vars(&m_Enemy)->ints[6], 2);
    CHECK_EQ_INT(M_Vars(&m_Enemy)->ints[5], 1);
    CHECK_EQ_INT(M_Vars(&m_Enemy)->ints[7], 1);
    // The leader is one call behind, so its turn of 0.25 counts.
    const float target = 0.5f + MATH_PI + 0.25f - MATH_TWO_PI;
    CHECK(fabsf(m_Enemy.move.circle.angle - (target * 0.02f)) < 1e-6f);
}

TEST(keep_formation_without_a_leader_does_nothing)
{
    M_SetUp();
    M_Vars(&m_Enemy)->ints[7] = 4;
    M_Run(ECL_FUNC_KEEP_FORMATION, 0);
    CHECK_EQ_INT(M_Vars(&m_Enemy)->ints[7], 4);
}

TEST(beams_test_the_player_and_graze_every_12_frames)
{
    M_SetUp();
    m_Enemy.move.abs_pos = (VEC3) { 100.0f, 50.0f, 0.0f };
    m_Enemy.move.pos = (VEC3) { 10.0f, 5.0f, 0.0f };
    M_Vars(&m_Enemy)->floats[0] = 4.0f;
    M_Vars(&m_Enemy)->floats[1] = 2.0f;
    m_Enemy.vm.rotation.z = 0.75f;
    Timer_Set(&m_Enemy.callbacks.timer, 23);
    Timer_Tick(&m_Enemy.callbacks.timer);
    M_Run(ECL_FUNC_BEAM_160, 0);
    CHECK_EQ_INT(fake_Player.laser_hit_count, 2);
    CHECK(fake_Player.laser_hits[0].can_graze);
    CHECK(fake_Player.laser_hits[0].size.y == 128.0f);
    CHECK(!fake_Player.laser_hits[1].can_graze);
    CHECK(fake_Player.laser_hits[1].size.x == 590.0f);
    CHECK(fake_Player.laser_hits[1].size.y == 160.0f);
    CHECK(fake_Player.laser_hits[1].origin.x == 96.0f);
    CHECK(fake_Player.laser_hits[1].origin.y == 48.0f);
    CHECK(fake_Player.laser_hits[1].pos.x == 295.0f + 96.0f);
    CHECK(fake_Player.laser_hits[1].pos.y == 48.0f);
    CHECK(fake_Player.laser_hits[1].angle == 0.75f);
    // The same frame grazes again; a frame off the interval only hits.
    M_Run(ECL_FUNC_BEAM_288, 0);
    CHECK_EQ_INT(fake_Player.laser_hit_count, 4);
    CHECK(fake_Player.laser_hits[2].size.y == 224.0f);
    CHECK(fake_Player.laser_hits[3].size.y == 288.0f);
    Timer_Tick(&m_Enemy.callbacks.timer);
    M_Run(ECL_FUNC_BEAM_240, 0);
    CHECK_EQ_INT(fake_Player.laser_hit_count, 5);
    CHECK(fake_Player.laser_hits[4].size.y == 240.0f);
    CHECK(fake_Player.laser_hits[4].origin.x == 6.0f);
    CHECK(fake_Player.laser_hits[4].origin.y == 3.0f);
}

TEST(toggle_marked_bullets_halts_the_followers_or_releases_them)
{
    M_SetUp();
    M_Lead(2);
    M_Vars(&m_Enemy)->ints[0] = 0x100000;
    M_Vars(&m_Enemy)->floats[0] = 1.5f;
    M_Vars(&m_Enemy)->floats[1] = 2.5f;
    M_Run(ECL_FUNC_TOGGLE_MARKED_BULLETS, 0);
    CHECK(fake_Bullet.toggle_mask == 0x100000);
    CHECK(fake_Bullet.toggle_angle == 1.5f);
    CHECK(fake_Bullet.toggle_speed == 2.5f);
    CHECK(m_Followers[0].flags.halted && m_Followers[1].flags.halted);
    CHECK(!m_Enemy.flags.halted);
    CHECK_EQ_INT(M_Interrupt(1), 2);
    M_Vars(&m_Enemy)->ints[1] = 1;
    M_Run(ECL_FUNC_TOGGLE_MARKED_BULLETS, 0);
    CHECK(!m_Followers[0].flags.halted && !m_Followers[1].flags.halted);
    CHECK_EQ_INT(M_Interrupt(0), 1);
    CHECK_EQ_INT(fake_Bullet.toggle_count, 2);
}

TEST(cycle_marked_bullets_takes_ints_0_and_floats_1)
{
    M_SetUp();
    M_Vars(&m_Enemy)->ints[0] = 4;
    M_Vars(&m_Enemy)->floats[1] = 3.0f;
    M_Run(ECL_FUNC_CYCLE_MARKED_BULLETS, 0);
    CHECK_EQ_INT(fake_Bullet.cycle_count, 1);
    CHECK(fake_Bullet.cycle_mask == 4);
    CHECK(fake_Bullet.cycle_speed == 3.0f);
}

TEST(tint_stage_red_tints_the_stage)
{
    M_SetUp();
    M_Run(ECL_FUNC_TINT_STAGE_RED, 0);
    CHECK(fake_Stage.tint == COLOR_ARGB(0xff, 0xc0, 0x30, 0x30));
}

TEST(mark_followers_near_bullets_starts_their_timer)
{
    M_SetUp();
    M_Lead(3);
    M_Vars(&m_Enemy)->ints[7] = 9;
    m_Followers[0].move.pos = (VEC3) { 100.0f, 100.0f, 0.0f };
    m_Followers[1].move.pos = (VEC3) { 100.0f, 164.0f, 0.0f };
    m_Followers[2].move.pos = (VEC3) { 100.0f, 110.0f, 0.0f };
    M_Vars(&m_Followers[2])->ints2[2] = 3;
    M_Bullet(5, (VEC3) { 100.0f, 100.0f, 0.0f })->flags = BULLET_FLAG_MARKED;
    M_Bullet(6, (VEC3) { 100.0f, 164.0f, 0.0f });
    M_Run(ECL_FUNC_MARK_FOLLOWERS_NEAR_BULLETS, 0);
    CHECK_EQ_INT(M_Vars(&m_Followers[0])->ints2[2], 60);
    CHECK_EQ_INT(M_Vars(&m_Followers[0])->ints[7], 9);
    CHECK_EQ_INT(M_Vars(&m_Followers[1])->ints2[2], 0);
    CHECK_EQ_INT(M_Vars(&m_Followers[2])->ints2[2], 3);
}

TEST(game_speed_slow_down_and_end_take_word_1)
{
    M_SetUp();
    M_Run(ECL_FUNC_SET_GAME_SPEED, 4);
    CHECK(GameTime_GetSpeed() == 0.25f);
    M_Run(ECL_FUNC_SLOW_DOWN, 2);
    CHECK(GameTime_GetSpeed() == 0.5f);
    CHECK_EQ_INT(fake_Bullet.slow_down_count, 1);
    CHECK_EQ_INT(M_Interrupt(0), 2);
    M_Run(ECL_FUNC_END_SLOW_DOWN, 2);
    CHECK(GameTime_GetSpeed() == 1.0f);
    CHECK_EQ_INT(fake_Bullet.end_slow_down_count, 1);
    CHECK_EQ_INT(M_Interrupt(1), 1);
}

TEST(session_reads_go_into_ints_0)
{
    M_SetUp();
    Session_SetPracticeSpellCard(42);
    M_Run(ECL_FUNC_GET_PRACTICE_CARD, 0);
    CHECK_EQ_INT(M_Vars(&m_Enemy)->ints[0], 42);
    Session_AddSpellCardCapture();
    Session_AddSpellCardCapture();
    M_Run(ECL_FUNC_GET_CAPTURES, 0);
    CHECK_EQ_INT(M_Vars(&m_Enemy)->ints[0], 2);
}

TEST(set_frozen_takes_word_1)
{
    M_SetUp();
    M_Run(ECL_FUNC_SET_FROZEN, 1);
    CHECK(g_Session->fight.frozen);
    CHECK_EQ_INT(M_Interrupt(0), 2);
    M_Run(ECL_FUNC_SET_FROZEN, 0);
    CHECK(!g_Session->fight.frozen);
    CHECK_EQ_INT(M_Interrupt(1), 1);
}

TEST(bullets_to_enemies_spawns_at_each_marked_bullet)
{
    M_SetUp();
    M_Vars(&m_Enemy)->ints2[2] = 12;
    M_Vars(&m_Enemy)->ints[3] = 77;
    BULLET *const marked = M_Bullet(3, (VEC3) { 30.0f, 40.0f, 0.0f });
    marked->flags = BULLET_FLAG_MARKED | BULLET_FLAG_SOUND;
    marked->angle = 1.25f;
    M_Bullet(4, (VEC3) { 50.0f, 60.0f, 0.0f });
    M_Run(ECL_FUNC_BULLETS_TO_ENEMIES, 0);
    CHECK_EQ_INT(fake_Enemy.spawn_count, 1);
    CHECK_EQ_INT(fake_Enemy.spawn_sub, 12);
    CHECK_EQ_INT(fake_Enemy.spawn_life, 800);
    CHECK(fake_Enemy.spawn_pos.x == 30.0f);
    CHECK(fake_Enemy.spawn_vars.floats[0] == 1.25f);
    CHECK_EQ_INT(fake_Enemy.spawn_vars.ints[3], 77);
    CHECK(M_Vars(&m_Enemy)->floats[0] == 1.25f);
    CHECK(marked->flags == BULLET_FLAG_SOUND);
}

TEST(drop_bomb_or_life_drops_a_bomb_while_the_player_bombs)
{
    M_SetUp();
    m_Enemy.move.pos = (VEC3) { 7.0f, 8.0f, 0.0f };
    M_Run(ECL_FUNC_DROP_BOMB_OR_LIFE, 0);
    Session_SetBomb(true);
    M_Run(ECL_FUNC_DROP_BOMB_OR_LIFE, 0);
    CHECK_EQ_INT(fake_Item.spawn_count, 2);
    CHECK_EQ_INT(fake_Item.spawns[0].type, ITEM_LIFE);
    CHECK_EQ_INT(fake_Item.spawns[1].type, ITEM_BOMB);
    CHECK_EQ_INT(fake_Item.spawns[1].state, ITEM_FALLING);
    CHECK(fake_Item.spawns[1].pos.x == 7.0f);
}
