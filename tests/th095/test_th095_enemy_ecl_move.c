#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "th095/enemy/ecl/file.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"

#include "core/base/memory.h"

#include <string.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory = nullptr;
static ENEMY m_Enemy = {};

// Writes b as test.ecl, loads it and starts m_Enemy on its subroutine 0
// with life 1.
static void M_Start(const char *const name, const ECL_BUILDER *const b)
{
    m_Directory = TestDir_Prepare(name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    EclBuilder_WriteFile(b, m_Directory, "test.ecl");
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyEcl_Load("test.ecl"), LOG_LEVEL_ERROR));
    GameTime_Resume();
    memset(&m_Enemy, 0, sizeof(m_Enemy));
    EnemyEcl_Init(&m_Enemy.script);
    m_Enemy.life = 1;
    m_Enemy.scripts.left = -1;
    EnemyEcl_StartSub(&m_Enemy.script.main, 0);
}

static void M_Stop(void)
{
    EnemyEcl_FreeThreads(&m_Enemy.script);
    EnemyEcl_Free();
    Th095Data_Unmount();
    Mem_Free(m_Directory);
}

TEST(a_motion_moves_the_enemy_by_its_speed_each_frame)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t speed = EclBuilder_Float(2.0f);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_POS, 0, EclBuilder_Float(1.5f), 0);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_MOTION, 0, 0, speed);
    ECL_BUILDER_INSTR(&b, sub, 2, ECL_OP_DELETE, 0, 0);
    M_Start("motion", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    EnemyEcl_ApplyVelocity(&m_Enemy);
    CHECK(m_Enemy.pos.x == 3.5f);
    CHECK(m_Enemy.pos.y == 0.0f);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    EnemyEcl_ApplyVelocity(&m_Enemy);
    CHECK(m_Enemy.pos.x == 5.5f);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}

TEST(a_move_to_ends_on_its_point_after_its_frames)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t x = EclBuilder_Float(8.0f);
    const uint32_t y = EclBuilder_Float(4.0f);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_MOVE_TO, 0, 4, ECL_EASE_LINEAR, x, y);
    ECL_BUILDER_INSTR(&b, sub, 8, ECL_OP_DELETE, 0, 0);
    M_Start("move_to", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    EnemyEcl_ApplyVelocity(&m_Enemy);
    CHECK(m_Enemy.pos.x > 0.0f && m_Enemy.pos.x < 8.0f);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
        EnemyEcl_ApplyVelocity(&m_Enemy);
    }
    CHECK(m_Enemy.pos.x == 8.0f);
    CHECK(m_Enemy.pos.y == 4.0f);
    CHECK(m_Enemy.flags.move == ENEMY_MOVE_VELOCITY);
    M_Stop();
}

TEST(the_bounds_clamp_the_position)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t ten = EclBuilder_Float(10.0f);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_BOUNDS, 0, 0, 0, ten, ten);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_SET_POS, 0, EclBuilder_Float(30.0f),
        EclBuilder_Float(-5.0f));
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    M_Start("bounds", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK(m_Enemy.flags.bounded);
    CHECK(m_Enemy.pos.x == 10.0f);
    CHECK(m_Enemy.pos.y == 0.0f);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}
