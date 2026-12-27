#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/file.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/laser_pool.h"
#include "th095/player.h"
#include "th095/render.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory = nullptr;
static ENEMY m_Enemy = {};

// Writes b as test.ecl with Aya's files, registers Aya and both pools,
// and starts m_Enemy at (0, 100) on subroutine 0 with life 1.
static void M_Start(const char *const name, const ECL_BUILDER *const b)
{
    m_Directory = TestDir_Prepare(name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    EclBuilder_WriteFile(b, m_Directory, "test.ecl");
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    Random_Seed(0);
    CHECK(Result_Log(PlayerCamera_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(LaserPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyEcl_Load("test.ecl"), LOG_LEVEL_ERROR));
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    EnemyEcl_Init(&m_Enemy.script);
    m_Enemy.life = 1;
    m_Enemy.scripts.left = -1;
    m_Enemy.pos = (VEC3) { 0.0f, 100.0f, 0.0f };
    EnemyEcl_StartSub(&m_Enemy.script.main, 0);
}

static void M_Stop(void)
{
    EnemyEcl_FreeThreads(&m_Enemy.script);
    EnemyEcl_Free();
    LaserPool_Remove();
    BulletPool_Remove();
    Player_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

// Runs the script's frame 0, which holds the instruction under test, and
// its frame 1, which deletes the enemy.
static void M_Run(void)
{
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
}

// Builds a script that fires one pattern of type 0 and color 1 with
// opcode, columns by rows, and then deletes the enemy.
static void M_Fire(
    ECL_BUILDER *const b, const int16_t opcode, const int32_t columns,
    const int32_t rows, const float speed1, const float speed2,
    const float angle1, const float angle2)
{
    EclBuilder_Init(b);
    const int32_t sub = EclBuilder_BeginSub(b);
    ECL_BUILDER_INSTR(
        b, sub, 0, opcode, 0, 0x10000u, (uint32_t)columns, (uint32_t)rows,
        EclBuilder_Float(speed1), EclBuilder_Float(speed2),
        EclBuilder_Float(angle1), EclBuilder_Float(angle2), 0);
    ECL_BUILDER_INSTR(b, sub, 1, ECL_OP_DELETE, 0, 0);
}

static float M_AimAngle(void)
{
    return Player_AngleFrom((VEC3) { 0.0f, 100.0f, 0.0f });
}

static const BULLET *M_Bullet(const int32_t index)
{
    return &g_BulletPool->bullets[index];
}

TEST(a_fan_at_aya_turns_angle1_toward_her)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_FAN_AT_PLAYER, 1, 1, 2.0f, 2.0f, 0.5f, 0.0f);
    M_Start("fan_at_player", &b);
    M_Run();
    CHECK(M_Bullet(0)->angle == Angle_AddNormalize(M_AimAngle() + 0.5f, 0.0f));
    CHECK(M_Bullet(0)->speed == 2.0f);
    CHECK_EQ_INT(M_Bullet(0)->color, 1);
    CHECK(M_Bullet(0)->pos.y == 100.0f);
    M_Stop();
}

TEST(a_fan_of_two_columns_spreads_half_of_angle2_each_way)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_FAN, 2, 1, 2.0f, 2.0f, 1.0f, 0.5f);
    M_Start("fan", &b);
    M_Run();
    CHECK(M_Bullet(0)->angle == 1.25f);
    CHECK(M_Bullet(1)->angle == 0.75f);
    M_Stop();
}

TEST(a_ring_at_aya_starts_its_first_column_toward_her)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_RING_AT_PLAYER, 2, 1, 2.0f, 2.0f, 0.0f, 0.0f);
    M_Start("ring_at_player", &b);
    M_Run();
    const float aim = M_AimAngle();
    CHECK(M_Bullet(0)->angle == Angle_AddNormalize(aim, 0.0f));
    const float second = aim + MATH_TWO_PI / 2.0f;
    CHECK(M_Bullet(1)->angle == Angle_AddNormalize(second, 0.0f));
    M_Stop();
}

TEST(a_ring_turns_each_row_by_angle2_and_slows_it)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_RING, 4, 2, 2.0f, 1.0f, 0.0f, 0.25f);
    M_Start("ring", &b);
    M_Run();
    CHECK(M_Bullet(0)->angle == 0.0f);
    CHECK(M_Bullet(0)->speed == 2.0f);
    CHECK(M_Bullet(4)->angle == 0.25f);
    CHECK(M_Bullet(4)->speed == 1.5f);
    M_Stop();
}

TEST(an_offset_ring_at_aya_is_turned_by_half_a_column)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_RING_OFFSET_AT_PLAYER, 2, 1, 2.0f, 2.0f, 0.0f, 0.0f);
    M_Start("ring_offset_at_player", &b);
    M_Run();
    const float angle = M_AimAngle() + MATH_PI / 2.0f;
    CHECK(M_Bullet(0)->angle == Angle_AddNormalize(angle, 0.0f));
    M_Stop();
}

TEST(an_offset_ring_is_turned_by_half_a_column)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_RING_OFFSET, 4, 1, 2.0f, 2.0f, 0.0f, 0.0f);
    M_Start("ring_offset", &b);
    M_Run();
    CHECK(M_Bullet(0)->angle == MATH_PI / 4.0f);
    M_Stop();
}

TEST(a_random_angle_lies_between_angle2_and_angle1)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_RANDOM_ANGLE, 8, 1, 2.0f, 2.0f, 1.0f, 0.5f);
    M_Start("random_angle", &b);
    M_Run();
    for (int32_t i = 0; i < 8; i++) {
        CHECK(M_Bullet(i)->angle >= 0.5f && M_Bullet(i)->angle <= 1.0f);
        CHECK(M_Bullet(i)->speed == 2.0f);
    }
    M_Stop();
}

TEST(a_ring_of_random_speeds_lies_between_speed2_and_speed1)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_RING_RANDOM_SPEED, 4, 1, 3.0f, 1.0f, 0.0f, 0.0f);
    M_Start("ring_random_speed", &b);
    M_Run();
    CHECK(M_Bullet(1)->angle == MATH_TWO_PI / 4.0f);
    for (int32_t i = 0; i < 4; i++) {
        CHECK(M_Bullet(i)->speed >= 1.0f && M_Bullet(i)->speed <= 3.0f);
    }
    M_Stop();
}

TEST(a_random_pattern_draws_both_its_angle_and_its_speed)
{
    ECL_BUILDER b;
    M_Fire(&b, ECL_OP_FIRE_RANDOM, 8, 1, 3.0f, 1.0f, 1.0f, 0.5f);
    M_Start("random", &b);
    M_Run();
    for (int32_t i = 0; i < 8; i++) {
        CHECK(M_Bullet(i)->angle >= 0.5f && M_Bullet(i)->angle <= 1.0f);
        CHECK(M_Bullet(i)->speed >= 1.0f && M_Bullet(i)->speed <= 3.0f);
    }
    M_Stop();
}

// Builds a script that spawns a line laser of type 0, color 2, speed 4,
// length 64 and width 8 with opcode at angle, and then deletes the enemy.
static void M_Line(ECL_BUILDER *const b, const int16_t opcode, float angle)
{
    EclBuilder_Init(b);
    const int32_t sub = EclBuilder_BeginSub(b);
    ECL_BUILDER_INSTR(
        b, sub, 0, opcode, 0, 0, 2, EclBuilder_Float(4.0f),
        EclBuilder_Float(angle), EclBuilder_Float(64.0f),
        EclBuilder_Float(8.0f));
    ECL_BUILDER_INSTR(b, sub, 1, ECL_OP_DELETE, 0, 0);
}

TEST(a_line_laser_starts_with_no_length_at_the_shot_position)
{
    ECL_BUILDER b;
    M_Line(&b, ECL_OP_LASER, 0.5f);
    M_Start("laser", &b);
    M_Run();
    const LASER *const laser = g_LaserPool->first;
    CHECK_EQ_INT(laser->spawn.kind, LASER_LINE);
    CHECK(laser->pos.y == 100.0f);
    CHECK(laser->angle == 0.5f);
    CHECK(laser->speed == 4.0f);
    CHECK(laser->length == 0.0f);
    CHECK(laser->spawn.max_length == 64.0f);
    CHECK(laser->width == 8.0f);
    CHECK_EQ_INT(laser->spawn.color, 2);
    M_Stop();
}

TEST(a_line_laser_at_aya_turns_its_angle_toward_her)
{
    ECL_BUILDER b;
    M_Line(&b, ECL_OP_LASER_AT_PLAYER, 0.5f);
    M_Start("laser_at_player", &b);
    M_Run();
    const float angle = Angle_AddNormalize(0.5f, M_AimAngle());
    CHECK(g_LaserPool->first->angle == angle);
    M_Stop();
}

// Builds a script that spawns a beam with opcode: angle 0.5, length 96,
// width 16, 10, 20, 30 and 40 frames, turn speed 0.125, velocity 1, 2.
static void M_Beam(ECL_BUILDER *const b, const int16_t opcode)
{
    EclBuilder_Init(b);
    const int32_t sub = EclBuilder_BeginSub(b);
    ECL_BUILDER_INSTR(
        b, sub, 0, opcode, 0, 0, 3, EclBuilder_Float(0.5f),
        EclBuilder_Float(96.0f), EclBuilder_Float(16.0f), 10, 20, 30, 40,
        EclBuilder_Float(0.125f), 0, EclBuilder_Float(1.0f),
        EclBuilder_Float(2.0f));
    ECL_BUILDER_INSTR(b, sub, 1, ECL_OP_DELETE, 0, 0);
}

TEST(a_beam_starts_at_its_length_and_waits_2_wide)
{
    ECL_BUILDER b;
    M_Beam(&b, ECL_OP_ROTATING_LASER);
    M_Start("beam", &b);
    M_Run();
    const LASER *const laser = g_LaserPool->first;
    CHECK_EQ_INT(laser->spawn.kind, LASER_BEAM);
    CHECK_EQ_INT(laser->state, LASER_WAITING);
    CHECK(laser->angle == 0.5f);
    CHECK(laser->length == 96.0f);
    CHECK(laser->width == 2.0f);
    CHECK(laser->speed == 8.0f);
    CHECK(laser->spawn.width == 16.0f);
    CHECK_EQ_INT(laser->spawn.wait_frames, 10);
    CHECK_EQ_INT(laser->spawn.shrink_frames, 40);
    CHECK(laser->spawn.turn_speed == 0.125f);
    CHECK(laser->spawn.velocity.x == 0.0f);
    M_Stop();
}

TEST(a_beam_at_aya_turns_its_angle_toward_her)
{
    ECL_BUILDER b;
    M_Beam(&b, ECL_OP_ROTATING_LASER_AT_PLAYER);
    M_Start("beam_at_player", &b);
    M_Run();
    const float angle = Angle_AddNormalize(0.5f, M_AimAngle());
    CHECK(g_LaserPool->first->angle == angle);
    M_Stop();
}

TEST(a_growing_beam_starts_with_no_length)
{
    ECL_BUILDER b;
    M_Beam(&b, ECL_OP_GROWING_LASER);
    M_Start("growing_beam", &b);
    M_Run();
    CHECK(g_LaserPool->first->length == 0.0f);
    CHECK(g_LaserPool->first->spawn.max_length == 96.0f);
    M_Stop();
}

TEST(a_moving_beam_takes_its_velocity_and_grows_slower)
{
    ECL_BUILDER b;
    M_Beam(&b, ECL_OP_MOVING_LASER);
    M_Start("moving_beam", &b);
    M_Run();
    const LASER *const laser = g_LaserPool->first;
    CHECK(laser->spawn.velocity.x == 1.0f);
    CHECK(laser->spawn.velocity.y == 2.0f);
    CHECK(laser->speed == 2.0f);
    M_Stop();
}

TEST(a_fast_moving_beam_grows_at_5)
{
    ECL_BUILDER b;
    M_Beam(&b, ECL_OP_MOVING_LASER_FAST);
    M_Start("fast_beam", &b);
    M_Run();
    CHECK(g_LaserPool->first->speed == 5.0f);
    CHECK(g_LaserPool->first->spawn.velocity.y == 2.0f);
    M_Stop();
}

TEST(clearing_the_bullets_fades_them_and_cancels_the_lasers)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_FIRE_RING, 0, 0, 1, 1, EclBuilder_Float(2.0f),
        EclBuilder_Float(2.0f), 0, 0, 0);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_LASER, 0, 0, 0, EclBuilder_Float(4.0f), 0,
        EclBuilder_Float(64.0f), EclBuilder_Float(8.0f));
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CLEAR_BULLETS, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    M_Start("clear", &b);
    M_Run();
    CHECK_EQ_INT(M_Bullet(0)->state, BULLET_FADING);
    CHECK_EQ_INT(g_LaserPool->first->state, LASER_REMOVED);
    M_Stop();
}
