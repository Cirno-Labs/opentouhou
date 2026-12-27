#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "th095/enemy/ecl/file.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/player.h"
#include "th095/session.h"
#include "th095/sound.h"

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

TEST(the_scene_opcodes_set_the_limits_and_the_score_multiplier)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    const uint32_t multiplier = EclBuilder_Float(1.5f);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_PHOTO_LIMIT, 0, 3);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_TIME_LIMIT, 0, 600);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_SCORE_MULTIPLIER, 0, multiplier);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    Session_Reset();
    PlayerCamera_SetPhotoLimit(0);
    M_Start("limits", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK_EQ_INT(g_PlayerCamera->photo_limit, 3);
    CHECK_EQ_INT(g_Session->time_left.current, 600);
    CHECK(g_Session->score_multiplier == 1.5f);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}

TEST(play_sound_queues_its_sound_effect)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(
        &b, sub, 0, ECL_OP_PLAY_SOUND, 0, (uint32_t)SOUND_EFFECT_NICE);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    Sound_Reset();
    M_Start("sound", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_NICE);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_DELETE);
    M_Stop();
}

TEST(end_death_fails_the_scene)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_END_DEATH, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 1, ECL_OP_DELETE, 0, 0);
    M_Start("end_death", &b);
    CHECK(EnemyEcl_RunEnemy(&m_Enemy) == ECL_RUN_CONTINUE);
    CHECK(g_Player->failed);
    M_Stop();
}
