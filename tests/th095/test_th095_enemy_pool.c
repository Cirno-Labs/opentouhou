#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "th095/anm.h"
#include "th095/enemy/ecl/file.h"
#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/player.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };

static char *m_Directory;

// Writes b as ecl1_a.ecl beside enm1.anm, and loads and registers the
// pool with them.
static void M_Start(const char *const name, const ECL_BUILDER *const b)
{
    m_Directory = TestDir_Prepare(name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    ANM_BUILDER anm;
    AnmBuilder_Init(&anm);
    AnmBuilder_Add(&anm, 16, 16, "@");
    AnmBuilder_WriteFile(&anm, m_Directory, "enm1.anm");
    EclBuilder_WriteFile(b, m_Directory, "ecl1_a.ecl");
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    PlayerCamera_SetPhotoLimit(0);
    CHECK(Result_Log(EnemyPool_Load(1, "ecl1_a.ecl"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Stop(void)
{
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

TEST(the_timeline_spawns_an_enemy_that_runs_until_it_deletes_itself)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t speed = EclBuilder_Float(2.0f);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_POS, 0, EclBuilder_Float(1.5f), 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_PHOTO_LIMIT, 0, 3);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_PHOTO_TARGET, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_TIME_LIMIT, 0, 600);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_MOTION, 0, 0, speed);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("spawn", &b);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 1);
    const ENEMY *const enemy = &g_EnemyPool->enemies[0];
    CHECK(g_EnemyPool->photo_targets[0] == enemy);
    CHECK(g_PlayerCamera->photo_limit == 3);
    CHECK(g_Session->time_left.current == 600);
    CHECK(enemy->pos.x == 3.5f);
    CHECK(enemy->pos.y == 0.0f);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 0);
    M_Stop();
}

TEST(the_timeout_restarts_the_boss_on_its_timeout_subroutine)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    const int32_t timeout = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SET_PHOTO_TARGET, 0, 0);
    ECL_BUILDER_INSTR(
        &b, main, 0, ECL_OP_SET_SLOT, 0, (uint32_t)timeout, ECL_SLOT_TIMEOUT);
    ECL_BUILDER_INSTR(&b, main, 100, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, timeout, 0, ECL_OP_SET_PHOTO_LIMIT, 0, 5);
    ECL_BUILDER_INSTR(&b, timeout, 1, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, main, 0.0f, 0.0f);
    M_Start("timeout", &b);
    Chain_RunCalc();
    CHECK(g_PlayerCamera->photo_limit == 0);
    EnemyPool_RestartPhotoTargets();
    Chain_RunCalc();
    CHECK(g_PlayerCamera->photo_limit == 5);
    Chain_RunCalc();
    CHECK(g_EnemyPool->count == 0);
    M_Stop();
}

TEST(a_spawned_enemy_takes_the_variables_of_its_spawner)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    const int32_t minion = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SET_INT, 1, ECL_VAR_INT_0, 7);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SPAWN, 0, (uint32_t)minion);
    ECL_BUILDER_INSTR(&b, main, 5, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, minion, 5, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, main, 10.0f, 20.0f);
    M_Start("spawn_op", &b);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    const ENEMY *const spawned = &g_EnemyPool->enemies[1];
    CHECK_EQ_INT(spawned->script.main.sub, minion);
    CHECK_EQ_INT(spawned->script.main.vars.ints[0], 7);
    CHECK(spawned->pos.x == 10.0f);
    CHECK(spawned->pos.y == 20.0f);
    M_Stop();
}

TEST(clear_enemies_spares_the_photo_targets)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    const int32_t minion = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SET_PHOTO_TARGET, 0, 0);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_SPAWN, 0, (uint32_t)minion);
    // The spawn runs the first frame of the boss, and the calc its second.
    ECL_BUILDER_INSTR(&b, main, 2, ECL_OP_CLEAR_ENEMIES, 0, 0);
    ECL_BUILDER_INSTR(&b, main, 5, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, minion, 5, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, main, 0.0f, 0.0f);
    M_Start("clear", &b);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 2);
    Chain_RunCalc();
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    CHECK(g_EnemyPool->photo_targets[0] == &g_EnemyPool->enemies[0]);
    M_Stop();
}
