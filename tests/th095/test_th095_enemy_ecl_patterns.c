#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/file.h"
#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/item_pool.h"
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
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    PlayerCamera_SetPhotoLimit(0);
    CHECK(Result_Log(EnemyPool_Load(1, "ecl1_a.ecl"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        Anm_Load(PLAYER_EFFECT_ANM_SLOT, "bullet.anm"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(ItemPool_Register(), LOG_LEVEL_ERROR));
}

static void M_Stop(void)
{
    ItemPool_Remove();
    BulletPool_Remove();
    EnemyPool_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(m_Directory);
}

static int32_t M_CountBullets(const BULLET_STATE state)
{
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        count += g_BulletPool->bullets[i].state == state;
    }
    return count;
}

TEST(function_0_bursts_the_death_effect_and_slows_the_game)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_CALL_FUNC, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 0.0f);
    M_Start("death", &b);
    // The spawn runs frame 0 and the pool's update frame 1 in the first
    // calc; frame 2 runs in the second.
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 1.0f);
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 0.25f);
    M_Stop();
}

TEST(a_frame_function_runs_each_frame_until_it_is_unset)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_FRAME_FUNC, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_SET_FRAME_FUNC, 0, -1);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 0.0f, 0.0f);
    M_Start("frame_func", &b);
    // Function 0 quarters the speed before each tick, so the script's
    // clock reaches frame 1 after four runs: the spawn's and the update's
    // in the first calc, one in each of the next two.
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
        CHECK(GameTime_GetSpeed() == 0.25f);
        GameTime_Resume();
    }
    Chain_RunCalc();
    CHECK(GameTime_GetSpeed() == 1.0f);
    M_Stop();
}

TEST(function_1_spawns_no_enemy_at_bullets_under_64_pixels_wide)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_FIRE_RING, 0, 0, 2, 1, 0, 0, 0, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_CALL_FUNC, 0, 1);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    M_Start("narrow_bullets", &b);
    // The call runs in the second calc; the test's bullets are 16 pixels
    // wide.
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_CountBullets(BULLET_FLYING), 2);
    CHECK_EQ_INT(g_EnemyPool->count, 1);
    M_Stop();
}

TEST(function_1_spawns_an_enemy_on_sub_0_at_each_wide_bullet)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t minion = EclBuilder_BeginSub(&b);
    const int32_t main = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, minion, 20, ECL_OP_DELETE, 0, 0);
    ECL_BUILDER_INSTR(&b, main, 0, ECL_OP_FIRE_RING, 0, 0, 2, 1, 0, 0, 0, 0, 0);
    ECL_BUILDER_INSTR(&b, main, 2, ECL_OP_CALL_FUNC, 0, 1);
    ECL_BUILDER_INSTR(&b, main, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, main, 10.0f, 20.0f);
    M_Start("wide_bullets", &b);
    // Widens the sprite of every test bullet to 64 pixels.
    Anm_GetFile(PLAYER_EFFECT_ANM_SLOT)->sprites[0].width = 64.0f;
    for (int32_t i = 0; i < 3; i++) {
        Chain_RunCalc();
    }
    CHECK_EQ_INT(M_CountBullets(BULLET_FLYING), 2);
    CHECK_EQ_INT(g_EnemyPool->count, 3);
    for (int32_t i = 1; i < 3; i++) {
        const ENEMY *const spawned = &g_EnemyPool->enemies[i];
        CHECK_EQ_INT(spawned->script.main.sub, minion);
        CHECK_EQ_INT(spawned->life, 1);
        CHECK(spawned->pos.x == 10.0f);
        CHECK(spawned->pos.y == 20.0f);
    }
    M_Stop();
}

// Aya stands at the origin: the enemy at (10, 20) is 500 squared pixels
// from her, the one at (0, 48) 2304.
TEST(function_6_slows_aya_near_the_enemy)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_CALL_FUNC, 0, 6);
    ECL_BUILDER_INSTR(&b, sub, 10, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, 10.0f, 20.0f);
    EclBuilder_Spawn(&b, 1, sub, 0.0f, 48.0f);
    M_Start("slow_aya", &b);
    CHECK(g_Player->pos.x == 0.0f && g_Player->pos.y == 0.0f);
    Chain_RunCalc();
    CHECK(g_Player->move_scale == 0.25f);
    Chain_RunCalc();
    CHECK(g_Player->move_scale == 0.5625f);
    M_Stop();
}
