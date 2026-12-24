#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_anm_builder.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/bullet_pool.h"
#include "th10/data.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"
#include "th10/laser_pool.h"
#include "th10/session.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>

#define M_SPRITE 3
#define M_STOP 63

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static uint8_t m_Bytes[4096] = {};
static char *m_Directory;

// Registers the bullet and enemy pools with a bullet.anm whose script 0
// stops on an 8 by 8 sprite, and an ECL file of subs, and spawns an enemy
// at (0, 100) running main.
static ENEMY *M_Spawn(
    const char *const case_name, const TH10_ECL_INSTR *const main,
    const int32_t count)
{
    static ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 64, 64, "@");
    AnmBuilder_AddSprite(anm, 0, 0.0f, 0.0f, 8.0f, 8.0f);
    const int32_t script = AnmBuilder_BeginScript(anm, 0);
    const uint32_t sprite = 0;
    AnmBuilder_Instr(anm, script, M_SPRITE, 0, 0, &sprite, 1);
    AnmBuilder_Instr(anm, script, M_STOP, 0, 0, nullptr, 0);
    AnmBuilder_End(anm, script);
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    AnmBuilder_WriteFile(&builder, m_Directory, "bullet.anm");
    const TH10_ECL_SUB subs[] = { { "main", main, count } };
    Th10Data_WriteFile(
        m_Directory, "stage01.ecl", m_Bytes,
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    GfxRecorder_Start();
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(LaserPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyPool_Register(1), LOG_LEVEL_ERROR));
    const ENEMY_SPAWN spawn = { .pos = { 0.0f, 100.0f, 0.0f } };
    return EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
}

static void M_Teardown(void)
{
    EnemyPool_Remove();
    LaserPool_Remove();
    BulletPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static TH10_ECL_INSTR M_Int3(
    const int16_t opcode, const int32_t a, const int32_t b, const int32_t c)
{
    return (TH10_ECL_INSTR) {
        .opcode = opcode,
        .arg_count = 3,
        .word_count = 3,
        .words = { { a }, { b }, { c } },
    };
}

static TH10_ECL_INSTR M_IntFloat2(
    const int16_t opcode, const int32_t a, const float b, const float c)
{
    TH10_ECL_INSTR instr = M_Int3(opcode, a, 0, 0);
    instr.words[1].f = b;
    instr.words[2].f = c;
    return instr;
}

static const TH10_ECL_INSTR m_Wait = {
    .opcode = ECL_OP_WAIT,
    .arg_count = 1,
    .word_count = 1,
    .words = { { 1000 } },
};

// Ends a sub after m_Wait, so the VM never runs past its last instruction.
static const TH10_ECL_INSTR m_Delete = { .opcode = ECL_OP_DELETE };

static int32_t M_Count(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        count += g_BulletPool->bullets[i].state != BULLET_FREE;
    }
    return count;
}

TEST(fire_shoots_the_set_up_pattern_from_the_offset)
{
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_RESET_SHOOTER, 0, 0, 0),
        M_Int3(ECL_OP_SET_SHOT_COUNT, 0, 4, 2),
        M_Int3(ECL_OP_SET_SHOT_AIM, 0, BULLET_AIM_RING, 0),
        M_IntFloat2(ECL_OP_SET_SHOT_SPEED, 0, 3.0f, 1.0f),
        M_IntFloat2(ECL_OP_SET_SHOT_ANGLE, 0, 0.25f, 0.0f),
        M_IntFloat2(ECL_OP_SET_SHOT_OFFSET, 0, 0.0f, 10.0f),
        M_Int3(ECL_OP_FIRE, 0, 0, 0),
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/shots/fire", main, 9);
    CHECK_EQ_INT(M_Count(), 8);
    const BULLET *const bullet = &g_BulletPool->bullets[0];
    CHECK(fabsf(bullet->angle - 0.25f) < 0.0001f);
    CHECK(bullet->speed == 3.0f);
    CHECK(g_BulletPool->bullets[4].speed == 2.0f);
    // RESET_SHOOTER's SPAWN_1 starts the bullet four frames back.
    CHECK_EQ_INT(bullet->state, BULLET_SPAWNING);
    const float back = 110.0f - 12.0f * sinf(0.25f);
    CHECK(fabsf(bullet->pos.y - back) < 0.001f);
    M_Teardown();
}

TEST(shot_ex_sets_a_command_and_copy_shooter_copies_it)
{
    // Operand 2 says the command is concurrent, operand 3 is its flag.
    TH10_ECL_INSTR ex = M_Int3(ECL_OP_SET_SHOT_EX, 1, 0, 1);
    ex.arg_count = 8;
    ex.word_count = 8;
    ex.words[3].i = BULLET_FLAG_WAIT;
    ex.words[4].i = 30;
    ex.words[5].i = 0;
    ex.words[6].f = 0.0f;
    ex.words[7].f = 0.0f;
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_RESET_SHOOTER, 1, 0, 0),
        ex,
        M_Int3(ECL_OP_COPY_SHOOTER, 2, 1, 0),
        M_Int3(ECL_OP_FIRE, 2, 0, 0),
        m_Wait,
        m_Delete,
    };
    ENEMY *const enemy = M_Spawn("th10/enemy/ecl/shots/ex", main, 6);
    CHECK_EQ_INT(
        (int32_t)enemy->shooters[2].commands[0].flag, BULLET_FLAG_WAIT);
    CHECK_EQ_INT(enemy->shooters[2].commands[0].concurrent, 1);
    CHECK_EQ_INT(enemy->shooters[2].commands[0].frames, 30);
    CHECK_EQ_INT((int32_t)g_BulletPool->bullets[0].running, BULLET_FLAG_WAIT);
    M_Teardown();
}

TEST(shot_range_holds_fire_near_the_player)
{
    TH10_ECL_INSTR range = M_Int3(ECL_OP_SET_SHOOT_RANGE, 0, 0, 0);
    range.arg_count = 1;
    range.word_count = 1;
    range.words[0].f = 200.0f;
    const TH10_ECL_INSTR main[] = {
        range,
        M_Int3(ECL_OP_RESET_SHOOTER, 0, 0, 0),
        M_Int3(ECL_OP_FIRE, 0, 0, 0),
        m_Wait,
        m_Delete,
    };
    // The fake player is at the origin, 100 away.
    M_Spawn("th10/enemy/ecl/shots/range", main, 5);
    CHECK_EQ_INT(M_Count(), 0);
    M_Teardown();
}

TEST(clear_radius_cancels_the_bullets_near_the_enemy)
{
    TH10_ECL_INSTR clear = M_Int3(ECL_OP_CLEAR_RADIUS, 0, 0, 0);
    clear.arg_count = 1;
    clear.word_count = 1;
    clear.words[0].f = 32.0f;
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_RESET_SHOOTER, 0, 0, 0),
        M_Int3(ECL_OP_FIRE, 0, 0, 0),
        clear,
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/shots/clear_radius", main, 5);
    CHECK_EQ_INT(g_BulletPool->bullets[0].state, BULLET_CANCELLED);
    M_Teardown();
}

TEST(clear_radius_cuts_only_the_laser_pieces_near_the_enemy)
{
    TH10_ECL_INSTR beam = M_Int3(ECL_OP_LASER_BEAM, ECL_VAR_I0, 0, 0);
    beam.param_mask = 1;
    beam.arg_count = 12;
    beam.word_count = 12;
    beam.words[4].f = 60.0f;
    beam.words[5].f = 60.0f;
    for (int32_t i = 6; i < 10; i++) {
        beam.words[i].i = 10;
    }
    beam.words[10].f = 16.0f;
    TH10_ECL_INSTR pos =
        M_IntFloat2(ECL_OP_SET_LASER_POS, ECL_VAR_I0, -30.0f, 100.0f);
    pos.param_mask = 1;
    TH10_ECL_INSTR clear = M_Int3(ECL_OP_CLEAR_RADIUS, 0, 0, 0);
    clear.arg_count = 1;
    clear.word_count = 1;
    clear.words[0].f = 5.0f;
    const TH10_ECL_INSTR main[] = { beam, pos, clear, m_Wait, m_Delete };
    // Pieces every 12 from x -24: the circle holds the third alone.
    M_Spawn("th10/enemy/ecl/shots/clear_radius_laser", main, 5);
    const LASER *const laser = LaserPool_Find(1);
    CHECK_EQ_INT(laser->cancelled, 0);
    CHECK(laser->length == 24.0f);
    CHECK_EQ_INT(g_LaserPool->count, 2);
    CHECK_EQ_INT(g_LaserPool->last->kind, LASER_LINE);
    M_Teardown();
}

TEST(speed_by_difficulty_picks_the_session_difficulty)
{
    TH10_ECL_INSTR speed = M_Int3(ECL_OP_SET_SHOT_SPEED_DIFFICULTY, 0, 0, 0);
    speed.arg_count = 9;
    speed.word_count = 9;
    for (int32_t i = 1; i < 9; i++) {
        speed.words[i].f = (float)i;
    }
    const TH10_ECL_INSTR main[] = { speed, m_Wait, m_Delete };
    Session_Reset();
    Session_SetDifficulty(DIFFICULTY_HARD);
    ENEMY *const enemy = M_Spawn("th10/enemy/ecl/shots/difficulty", main, 3);
    CHECK(enemy->shooters[0].speed1 == 3.0f);
    CHECK(enemy->shooters[0].speed2 == 7.0f);
    Session_Reset();
    M_Teardown();
}

TEST(angle_to_player_stores_the_angle_in_a_variable)
{
    TH10_ECL_INSTR angle = M_Int3(ECL_OP_ANGLE_TO_PLAYER, 0, 0, 0);
    angle.param_mask = 1;
    angle.words[0].f = (float)ECL_VAR_F1;
    angle.words[1].f = 0.0f;
    angle.words[2].f = -10.0f;
    const TH10_ECL_INSTR main[] = { angle, m_Wait, m_Delete };
    ENEMY *const enemy = M_Spawn("th10/enemy/ecl/shots/angle", main, 3);
    CHECK(fabsf(enemy->float_vars[1] - MATH_PI / 2.0f) < 0.0001f);
    M_Teardown();
}

TEST(beam_stores_its_id_for_the_laser_setters)
{
    TH10_ECL_INSTR beam = M_Int3(ECL_OP_LASER_BEAM, ECL_VAR_I0, 0, 0);
    beam.param_mask = 1;
    beam.arg_count = 12;
    beam.word_count = 12;
    beam.words[3].f = 1.0f;
    beam.words[4].f = 50.0f;
    beam.words[5].f = 50.0f;
    for (int32_t i = 6; i < 10; i++) {
        beam.words[i].i = 10;
    }
    beam.words[10].f = 16.0f;
    TH10_ECL_INSTR width =
        M_IntFloat2(ECL_OP_SET_LASER_44, ECL_VAR_I0, 6.0f, 0);
    width.param_mask = 1;
    width.arg_count = 2;
    width.word_count = 2;
    TH10_ECL_INSTR pos =
        M_IntFloat2(ECL_OP_SET_LASER_POS, ECL_VAR_I0, 5.0f, 7.0f);
    pos.param_mask = 1;
    const TH10_ECL_INSTR main[] = { beam, width, pos, m_Wait, m_Delete };
    ENEMY *const enemy = M_Spawn("th10/enemy/ecl/shots/beam", main, 5);
    CHECK_EQ_INT(enemy->int_vars[0], 1);
    const LASER *const laser = LaserPool_Find(1);
    CHECK(laser != nullptr);
    CHECK_EQ_INT(laser->kind, LASER_BEAM);
    CHECK(laser->angle == 1.0f);
    CHECK(laser->target_width == 16.0f);
    CHECK(laser->width == 6.0f);
    CHECK(laser->pos.x == 5.0f && laser->pos.y == 7.0f);
    M_Teardown();
}

TEST(line_lasers_fire_from_shooter_0)
{
    TH10_ECL_INSTR line = M_Int3(ECL_OP_LASER_LINE, 0, 0, 0);
    line.arg_count = 8;
    line.word_count = 8;
    line.words[3].f = 2.0f;
    line.words[5].f = 64.0f;
    line.words[7].f = 8.0f;
    const TH10_ECL_INSTR main[] = {
        M_IntFloat2(ECL_OP_SET_SHOT_OFFSET, 0, 4.0f, 0.0f),
        line,
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/shots/line", main, 4);
    const LASER *const laser = g_LaserPool->first;
    CHECK(laser != nullptr);
    CHECK_EQ_INT(laser->kind, LASER_LINE);
    CHECK(laser->pos.x == 4.0f && laser->pos.y == 100.0f);
    CHECK(laser->max_length == 64.0f);
    CHECK(laser->width == 8.0f);
    M_Teardown();
}

static TH10_ECL_INSTR M_LineEx(const int16_t opcode)
{
    TH10_ECL_INSTR line = M_Int3(opcode, 0, 0, 0);
    line.arg_count = 8;
    line.word_count = 8;
    line.words[3].f = 2.0f;
    line.words[5].f = 64.0f;
    line.words[7].f = 8.0f;
    return line;
}

TEST(line_lasers_ex_take_the_commands_of_shooter_0)
{
    TH10_ECL_INSTR ex = M_Int3(ECL_OP_SET_SHOT_EX, 0, 0, 0);
    ex.arg_count = 8;
    ex.word_count = 8;
    ex.words[3].i = BULLET_FLAG_WAIT;
    ex.words[4].i = 30;
    ex.words[5].i = 0;
    ex.words[6].f = 0.0f;
    ex.words[7].f = 0.0f;
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_RESET_SHOOTER, 0, 0, 0),
        ex,
        M_LineEx(ECL_OP_LASER_LINE_EX),
        M_LineEx(ECL_OP_LASER_LINE_EX_UNFLAGGED),
        M_LineEx(ECL_OP_LASER_LINE),
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/shots/line_ex", main, 7);
    const LASER *const flagged = g_LaserPool->first;
    const LASER *const unflagged = flagged->next;
    const LASER *const plain = unflagged->next;
    CHECK(flagged->spawn.additive);
    CHECK(!unflagged->spawn.additive);
    CHECK_EQ_INT((int32_t)flagged->spawn.commands[0].flag, BULLET_FLAG_WAIT);
    CHECK_EQ_INT(unflagged->spawn.commands[0].frames, 30);
    CHECK_EQ_INT((int32_t)plain->spawn.commands[0].flag, 0);
    M_Teardown();
}

static TH10_ECL_INSTR M_BeamEx(const int16_t opcode)
{
    TH10_ECL_INSTR beam = M_Int3(opcode, 0, 0, 0);
    beam.arg_count = 12;
    beam.word_count = 12;
    beam.words[5].f = 50.0f;
    for (int32_t i = 6; i < 10; i++) {
        beam.words[i].i = 10;
    }
    beam.words[10].f = 16.0f;
    return beam;
}

TEST(beams_ex_fire_as_the_plain_beams_without_commands)
{
    TH10_ECL_INSTR ex = M_Int3(ECL_OP_SET_SHOT_EX, 0, 0, 0);
    ex.arg_count = 8;
    ex.word_count = 8;
    ex.words[3].i = BULLET_FLAG_WAIT;
    ex.words[4].i = 30;
    const TH10_ECL_INSTR main[] = {
        M_Int3(ECL_OP_RESET_SHOOTER, 0, 0, 0),
        ex,
        M_BeamEx(ECL_OP_LASER_BEAM_EX),
        M_BeamEx(ECL_OP_LASER_BEAM_EX_UNFLAGGED),
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/shots/beam_ex", main, 6);
    const LASER *const flagged = g_LaserPool->first;
    const LASER *const unflagged = flagged->next;
    CHECK_EQ_INT(flagged->kind, LASER_BEAM);
    CHECK_EQ_INT(unflagged->kind, LASER_BEAM);
    CHECK(flagged->spawn.additive);
    CHECK(!unflagged->spawn.additive);
    CHECK(flagged->target_width == 16.0f);
    CHECK_EQ_INT((int32_t)flagged->spawn.commands[0].flag, 0);
    CHECK_EQ_INT(unflagged->spawn.commands[0].frames, 0);
    M_Teardown();
}

TEST(free_lasers_frees_every_laser_at_the_next_update)
{
    const TH10_ECL_INSTR free_lasers = {
        .opcode = ECL_OP_FREE_LASERS,
    };
    const TH10_ECL_INSTR main[] = {
        M_LineEx(ECL_OP_LASER_LINE),
        free_lasers,
        m_Wait,
        m_Delete,
    };
    M_Spawn("th10/enemy/ecl/shots/free_lasers", main, 4);
    CHECK_EQ_INT(g_LaserPool->first->cancelled, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(g_LaserPool->count, 0);
    M_Teardown();
}

TEST(shot_count_by_rank_3_picks_the_counts_of_the_rank)
{
    TH10_ECL_INSTR count = M_Int3(ECL_OP_SET_SHOT_COUNT_RANK_3, 0, 0, 0);
    count.arg_count = 7;
    count.word_count = 7;
    for (int32_t i = 1; i < 7; i++) {
        count.words[i].i = i;
    }
    const TH10_ECL_INSTR main[] = { count, m_Wait, m_Delete };
    Session_Reset();
    Session_AddRank(512);
    ENEMY *enemy = M_Spawn("th10/enemy/ecl/shots/rank_high", main, 3);
    CHECK_EQ_INT(enemy->shooters[0].columns, 5);
    CHECK_EQ_INT(enemy->shooters[0].rows, 6);
    M_Teardown();
    Session_AddRank(-1025);
    enemy = M_Spawn("th10/enemy/ecl/shots/rank_low", main, 3);
    CHECK_EQ_INT(enemy->shooters[0].columns, 1);
    CHECK_EQ_INT(enemy->shooters[0].rows, 2);
    M_Teardown();
    Session_Reset();
}

// Spawns an enemy that sets the speeds of shooter 0 and the counts of
// shooter 1 with opcodes speed and count at rank: operand n is n, as a
// float for the speeds.
static ENEMY *M_SpawnRankShooters(
    const char *const name, const int16_t speed, const int16_t count,
    const int32_t rank)
{
    TH10_ECL_INSTR speeds = M_Int3(speed, 0, 0, 0);
    TH10_ECL_INSTR counts = M_Int3(count, 1, 0, 0);
    speeds.arg_count = 11;
    speeds.word_count = 11;
    counts.arg_count = 11;
    counts.word_count = 11;
    for (int32_t i = 1; i < 11; i++) {
        speeds.words[i].f = (float)i;
        counts.words[i].i = i;
    }
    const TH10_ECL_INSTR main[] = { speeds, counts, m_Wait, m_Delete };
    Session_Reset();
    Session_AddRank(rank);
    return M_Spawn(name, main, 4);
}

TEST(shot_rank_opcodes_pick_or_blend_the_pairs_of_the_rank)
{
    ENEMY *enemy = M_SpawnRankShooters(
        "th10/enemy/ecl/shots/rank_5_high", ECL_OP_SET_SHOT_SPEED_RANK_5,
        ECL_OP_SET_SHOT_COUNT_RANK_5, 600);
    CHECK(enemy->shooters[0].speed1 == 9.0f);
    CHECK(enemy->shooters[0].speed2 == 10.0f);
    CHECK_EQ_INT(enemy->shooters[1].columns, 9);
    CHECK_EQ_INT(enemy->shooters[1].rows, 10);
    M_Teardown();
    enemy = M_SpawnRankShooters(
        "th10/enemy/ecl/shots/rank_5_low", ECL_OP_SET_SHOT_SPEED_RANK_5,
        ECL_OP_SET_SHOT_COUNT_RANK_5, -500);
    CHECK(enemy->shooters[0].speed1 == 3.0f);
    CHECK_EQ_INT(enemy->shooters[1].columns, 3);
    CHECK_EQ_INT(enemy->shooters[1].rows, 4);
    M_Teardown();
    enemy = M_SpawnRankShooters(
        "th10/enemy/ecl/shots/rank_3", ECL_OP_SET_SHOT_SPEED_RANK_3,
        ECL_OP_SET_SHOT_COUNT_RANK_3, 0);
    CHECK(enemy->shooters[0].speed1 == 3.0f);
    CHECK(enemy->shooters[0].speed2 == 4.0f);
    M_Teardown();
    // Operands 1 and 2 hold at rank -1024, 3 and 4 at 1024.
    enemy = M_SpawnRankShooters(
        "th10/enemy/ecl/shots/rank_lerp", ECL_OP_SET_SHOT_SPEED_RANK_LERP,
        ECL_OP_SET_SHOT_COUNT_RANK_LERP, 512);
    CHECK(enemy->shooters[0].speed1 == 2.5f);
    CHECK(enemy->shooters[0].speed2 == 3.5f);
    CHECK_EQ_INT(enemy->shooters[1].columns, 2);
    CHECK_EQ_INT(enemy->shooters[1].rows, 3);
    M_Teardown();
    Session_Reset();
}
