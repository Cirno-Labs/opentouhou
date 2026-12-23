#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/fakes/fake.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/data.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/pool.h"
#include "th10/game_time.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_UNSET -999999.0f

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static uint8_t m_Bytes[4096] = {};
static char *m_Directory;

static const TH10_ECL_INSTR m_Wait = {
    .opcode = ECL_OP_WAIT,
    .arg_count = 1,
    .word_count = 1,
    .words = { { 1000 } },
};

// Registers the enemy pool with an ECL file whose main runs instrs,
// waits and ends, spawns an enemy at pos running main, and runs the update that
// skips it.
static ENEMY *M_Spawn(
    const char *const case_name, const TH10_ECL_INSTR *const instrs,
    const int32_t count, const VEC3 pos, const bool mirrored)
{
    TH10_ECL_INSTR main[8] = {};
    memcpy(main, instrs, (size_t)count * sizeof(*instrs));
    main[count] = m_Wait;
    main[count + 1] = (TH10_ECL_INSTR) { .opcode = ECL_OP_DELETE };
    const TH10_ECL_SUB subs[] = { { "main", main, count + 2 } };
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    Th10Data_WriteFile(
        m_Directory, "stage01.ecl", m_Bytes,
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, 1));
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    memset(&fake_PlayerState, 0, sizeof(fake_PlayerState));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(EnemyPool_Register(1), LOG_LEVEL_ERROR));
    const ENEMY_SPAWN spawn = { .pos = pos, .mirrored = mirrored };
    ENEMY *const enemy = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    Chain_RunCalc();
    return enemy;
}

static void M_Teardown(void)
{
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

static void M_Run(const int32_t frames)
{
    for (int32_t i = 0; i < frames; i++) {
        Chain_RunCalc();
    }
}

// Builds opcode with the time and mode operands, then a and b.
static TH10_ECL_INSTR M_Timed(
    const int16_t opcode, const int32_t time, const int32_t mode, const float a,
    const float b)
{
    return (TH10_ECL_INSTR) {
        .opcode = opcode,
        .arg_count = 4,
        .word_count = 4,
        .words = { { time }, { mode }, { .f = a }, { .f = b } },
    };
}

static bool M_Near(const float value, const float expected)
{
    return fabsf(value - expected) < 0.001f;
}

// Builds an orbit opcode with angle, turn, radius and radius step, after
// the time and mode operands when timed.
static TH10_ECL_INSTR M_Orbit(
    const int16_t opcode, const bool timed, const float angle, const float turn,
    const float radius, const float radius_step)
{
    TH10_ECL_INSTR instr = { .opcode = opcode };
    if (timed) {
        instr.words[instr.word_count++].i = 4;
        instr.words[instr.word_count++].i = ANM_EASE_LINEAR;
    }
    instr.words[instr.word_count++].f = angle;
    instr.words[instr.word_count++].f = turn;
    instr.words[instr.word_count++].f = radius;
    instr.words[instr.word_count++].f = radius_step;
    instr.arg_count = (uint8_t)instr.word_count;
    return instr;
}

TEST(move_pos_time_eases_to_the_set_coordinates)
{
    const TH10_ECL_INSTR main[] = {
        M_Timed(ECL_OP_MOVE_POS_TIME_ABS, 10, ANM_EASE_LINEAR, 50.0f, M_UNSET),
    };
    const ENEMY *const enemy = M_Spawn(
        "th10/enemy/ecl/move/pos_time", main, 1, (VEC3) { 0.0f, 100.0f, 0.0f },
        false);
    M_Run(5);
    CHECK(M_Near(enemy->abs.pos.x, 25.0f));
    CHECK(M_Near(enemy->abs.pos.y, 100.0f));
    M_Run(5);
    CHECK(M_Near(enemy->final.pos.x, 50.0f));
    CHECK_EQ_INT(enemy->abs_path.end_time, 0);
    M_Run(1);
    CHECK(M_Near(enemy->final.pos.x, 50.0f));
    M_Teardown();
}

TEST(move_vel_time_eases_the_heading_the_short_way_mirrored)
{
    const TH10_ECL_INSTR main[] = {
        M_Timed(ECL_OP_MOVE_VEL_TIME_ABS, 4, ANM_EASE_LINEAR, 0.0f, 2.0f),
    };
    const ENEMY *const enemy = M_Spawn(
        "th10/enemy/ecl/move/vel_time", main, 1, (VEC3) { 0.0f, 100.0f, 0.0f },
        true);
    // Mirrored, angle 0 is pi, which the heading reaches from 2 pi.
    CHECK(M_Near(enemy->abs_heading.start[0], MATH_TWO_PI));
    M_Run(2);
    CHECK(M_Near(enemy->abs.speed, 1.0f));
    CHECK(M_Near(enemy->abs.angle, -MATH_HALF_PI));
    M_Run(2);
    CHECK(M_Near(fabsf(enemy->abs.angle), MATH_PI));
    CHECK(M_Near(enemy->abs.speed, 2.0f));
    M_Teardown();
}

TEST(move_vel_time_adds_its_steps_without_end)
{
    const TH10_ECL_INSTR main[] = {
        M_Timed(ECL_OP_MOVE_VEL_TIME_REL, -1, ANM_EASE_ADD, M_UNSET, 0.5f),
    };
    const ENEMY *const enemy = M_Spawn(
        "th10/enemy/ecl/move/vel_add", main, 1, (VEC3) { 0.0f, 100.0f, 0.0f },
        false);
    M_Run(3);
    CHECK(M_Near(enemy->rel.speed, 1.5f));
    CHECK(M_Near(enemy->rel.angle, 0.0f));
    CHECK(M_Near(enemy->final.pos.x, 3.0f));
    M_Teardown();
}

TEST(move_random_slows_down_away_from_the_edges)
{
    const TH10_ECL_INSTR bounds = {
        .opcode = ECL_OP_SET_BOUNDS,
        .arg_count = 4,
        .word_count = 4,
        .words = { { .f = 0.0f },
                   { .f = 200.0f },
                   { .f = 100.0f },
                   { .f = 100.0f },
        },
    };
    TH10_ECL_INSTR random =
        M_Timed(ECL_OP_MOVE_RANDOM_ABS, 10, ANM_EASE_LINEAR, 3.0f, 0.0f);
    random.arg_count = 3;
    random.word_count = 3;
    const TH10_ECL_INSTR main[] = { bounds, random };
    // In the left quarter and the top quarter of the bounds: it goes right
    // and down.
    const ENEMY *const enemy = M_Spawn(
        "th10/enemy/ecl/move/random", main, 2, (VEC3) { -40.0f, 160.0f, 0.0f },
        false);
    const float angle = enemy->abs_heading.start[0];
    CHECK(angle >= 0.0f && angle <= MATH_PI_RATIO(1, 3));
    M_Run(1);
    CHECK(M_Near(enemy->abs.speed, 2.7f));
    CHECK(M_Near(enemy->abs.angle, angle));
    M_Run(9);
    CHECK(enemy->abs.speed == 0.0f);
    M_Teardown();
}

TEST(move_circle_orbits_where_it_started)
{
    TH10_ECL_INSTR step =
        M_Orbit(ECL_OP_MOVE_ORBIT_ABS, false, M_UNSET, M_UNSET, M_UNSET, 4.0f);
    step.time = 1;
    const TH10_ECL_INSTR main[] = {
        M_Orbit(ECL_OP_MOVE_ORBIT_ABS, false, 0.0f, MATH_PI, 10.0f, 2.0f),
        step,
    };
    const ENEMY *const enemy = M_Spawn(
        "th10/enemy/ecl/move/circle", main, 2, (VEC3) { 0.0f, 100.0f, 0.0f },
        false);
    CHECK(enemy->abs.orbit);
    M_Run(1);
    CHECK(M_Near(enemy->abs.radius, 12.0f));
    CHECK(M_Near(enemy->final.pos.x, -12.0f));
    CHECK(M_Near(enemy->final.pos.y, 100.0f));
    // The second opcode keeps the centre, the angle and the turn.
    M_Run(1);
    CHECK(M_Near(enemy->abs.radius, 16.0f));
    CHECK(M_Near(enemy->final.pos.x, 16.0f));
    CHECK(M_Near(enemy->final.pos.y, 100.0f));
    M_Teardown();
}

TEST(move_circle_time_eases_the_radius_around_where_it_is)
{
    const TH10_ECL_INSTR main[] = {
        M_Orbit(
            ECL_OP_MOVE_ORBIT_TIME_REL, true, M_UNSET, M_UNSET, 8.0f, M_UNSET),
    };
    const ENEMY *const enemy = M_Spawn(
        "th10/enemy/ecl/move/circle_time", main, 1,
        (VEC3) { 0.0f, 100.0f, 0.0f }, false);
    CHECK(enemy->rel.orbit);
    CHECK(!enemy->abs.orbit);
    M_Run(1);
    CHECK(M_Near(enemy->rel.radius, 2.0f));
    CHECK(M_Near(enemy->final.pos.x, 2.0f));
    M_Run(3);
    CHECK(M_Near(enemy->final.pos.x, 8.0f));
    CHECK_EQ_INT(enemy->rel_orbit.end_time, 0);
    CHECK_EQ_INT(enemy->rel_heading.end_time, 0);
    M_Run(1);
    CHECK(M_Near(enemy->final.pos.x, 8.0f));
    CHECK(M_Near(enemy->final.pos.y, 100.0f));
    M_Teardown();
}
