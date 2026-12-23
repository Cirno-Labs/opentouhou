#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th10/th10_data.h"
#include "tests/th10/th10_ecl_builder.h"
#include "th10/anm.h"
#include "th10/data.h"
#include "th10/enemy/ecl/file.h"
#include "th10/enemy/pool.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>

static const TH10_DATA_FILE m_Version = { "th10_0100a.ver", "0100a" };
static uint8_t m_Bytes[4096] = {};
static char *m_Directory = nullptr;

static void M_Register(
    const char *const case_name, const TH10_ECL_SUB *const subs,
    const int32_t count)
{
    m_Directory = TestDir_Prepare(case_name);
    Th10Data_WriteArchive(m_Directory, &m_Version, 1);
    Th10Data_WriteFile(
        m_Directory, "stage01.ecl", m_Bytes,
        Th10Ecl_Build(m_Bytes, sizeof(m_Bytes), nullptr, 0, subs, count));
    CHECK(Result_Log(Th10Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    Anm_Init(&g_HeapAllocator);
    Chain_Init();
    CHECK(Result_Log(EnemyPool_Register(1), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th10Data_Unmount();
    Mem_Free(m_Directory);
}

// Spawns an enemy that waits, and runs the update that skips it.
static ENEMY *M_SpawnWaiting(const char *const case_name, const VEC3 pos)
{
    static const TH10_ECL_INSTR main[] = {
        {
            .opcode = ECL_OP_WAIT,
            .arg_count = 1,
            .word_count = 1,
            .words = { { 1000 } },
        },
        { .opcode = ECL_OP_DELETE },
    };
    static const TH10_ECL_SUB subs[] = { { "main", main, 2 } };
    M_Register(case_name, subs, 1);
    const ENEMY_SPAWN spawn = { .pos = pos };
    ENEMY *const enemy = EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    Chain_RunCalc();
    return enemy;
}

TEST(leaves_the_play_area_only_after_it_was_in_it)
{
    ENEMY *const enemy =
        M_SpawnWaiting("offscreen", (VEC3) { 0.0f, 440.0f, 0.0f });
    enemy->abs.speed = 10.0f;
    enemy->abs.angle = MATH_HALF_PI;
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    M_Teardown();

    const ENEMY *const outside =
        M_SpawnWaiting("offscreen_unseen", (VEC3) { 0.0f, 500.0f, 0.0f });
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK((outside->flags & ENEMY_FLAG_SEEN) == 0);
    M_Teardown();
}

TEST(stays_within_its_bounds)
{
    ENEMY *const enemy =
        M_SpawnWaiting("bounds", (VEC3) { 0.0f, 100.0f, 0.0f });
    enemy->flags |= ENEMY_FLAG_LIMITED;
    enemy->limit_center = (VEC2) { 0.0f, 100.0f };
    enemy->limit_size = (VEC2) { 20.0f, 20.0f };
    enemy->abs.speed = 15.0f;
    Chain_RunCalc();
    CHECK(enemy->final.pos.x == 10.0f && enemy->final.pos.y == 100.0f);
    CHECK(enemy->abs.pos.x == 10.0f);
    M_Teardown();
}

TEST(faces_the_way_it_moves)
{
    ENEMY *const enemy =
        M_SpawnWaiting("facing", (VEC3) { 0.0f, 100.0f, 0.0f });
    enemy->flags |= ENEMY_FLAG_FACES;
    enemy->abs.speed = 2.0f;
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->facing, 1);
    enemy->abs.angle = MATH_PI;
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->facing, -1);
    // Below 0.1 a frame, it turns back to still.
    enemy->abs.speed = 0.05f;
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->facing, 0);
    M_Teardown();
}

TEST(orbits_its_centre)
{
    ENEMY *const enemy = M_SpawnWaiting("orbit", (VEC3) { 0.0f, 100.0f, 0.0f });
    enemy->abs.orbit = true;
    enemy->abs.velocity = (VEC3) { 0.0f, 100.0f, 0.0f };
    enemy->abs.radius = 10.0f;
    enemy->abs.radius_step = 5.0f;
    enemy->abs.angle = 0.0f;
    enemy->abs.speed = MATH_HALF_PI;
    Chain_RunCalc();
    CHECK(enemy->abs.radius == 15.0f);
    CHECK(fabsf(enemy->abs.angle - MATH_HALF_PI) < 1e-6f);
    CHECK(fabsf(enemy->abs.pos.x) <= 0.01f);
    CHECK(enemy->abs.pos.y == 115.0f);
    M_Teardown();
}

TEST(spawns_at_its_position_and_leaves_when_its_script_ends)
{
    const TH10_ECL_INSTR main[] = {
        { .time = 2, .opcode = ECL_OP_DELETE },
    };
    const TH10_ECL_SUB subs[] = { { "main", main, 1 } };
    M_Register("spawn", subs, 1);
    const ENEMY_SPAWN spawn = { .pos = { 10.0f, 20.0f, 0.0f }, .life = 5 };
    const ENEMY *const enemy =
        EnemyPool_Spawn(&spawn, EnemyEcl_FindSub("main"));
    CHECK(enemy->final.pos.x == 10.0f && enemy->final.pos.y == 20.0f);
    CHECK_EQ_INT(enemy->life, 5);
    CHECK_EQ_INT(enemy->timer.current, 1);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    // The first update skips the enemy, which ran at its spawn; the
    // second runs its frame 1 and the third its delete.
    Chain_RunCalc();
    CHECK_EQ_INT(enemy->timer.current, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 0);
    CHECK(g_EnemyPool->first == nullptr);
    M_Teardown();
}
