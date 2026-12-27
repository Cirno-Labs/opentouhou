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
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/item_pool.h"
#include "th095/laser_pool.h"
#include "th095/photo/score.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "stg/chain.h"

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };

static char *m_Directory;

// Mounts the data and registers Aya and the pools.
static void M_Begin(void)
{
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    CHECK(Result_Log(PlayerCamera_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(BulletPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(ItemPool_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(LaserPool_Register(), LOG_LEVEL_ERROR));
    Session_Reset();
    Session_StartScene();
}

// Loads Aya's files, whose bullet.anm the bullets draw from, and registers
// Aya and the pools.
static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    M_Begin();
}

static void M_Teardown(void)
{
    LaserPool_Remove();
    ItemPool_Remove();
    BulletPool_Remove();
    Player_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

static BULLET_SHOOTER M_Shooter(const float x, const float y)
{
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = (VEC3) { x, y, 0.0f };
    shooter.aim = BULLET_AIM_RING;
    shooter.columns = 1;
    shooter.rows = 1;
    return shooter;
}

static const VEC3 m_Center = { 0.0f, 100.0f, 0.0f };
static const VEC3 m_Size = { 64.0f, 48.0f, 0.0f };
static const VEC3 m_Away = { 150.0f, 400.0f, 0.0f };

TEST(an_empty_frame_scores_nothing)
{
    M_Setup("empty");
    const PHOTO_SCORE photo = PhotoScore_Take(m_Center, m_Size, m_Away);
    CHECK_EQ_INT(photo.score, 0);
    CHECK_EQ_INT(photo.flags, PHOTO_SCORE_EMPTY);
    CHECK(photo.distance_rate == 1.2f);
    CHECK(photo.boss_rate == 1.2f);
    M_Teardown();
}

TEST(aya_alone_in_the_frame_earns_the_no_bullets_bonus)
{
    M_Setup("self");
    const PHOTO_SCORE photo = PhotoScore_Take(m_Center, m_Size, m_Center);
    CHECK_EQ_INT(photo.flags, PHOTO_SCORE_SELF | PHOTO_SCORE_NO_BULLETS);
    CHECK_EQ_INT(photo.score, 120);
    M_Teardown();
}

TEST(the_bullets_in_the_frame_score_by_their_width_and_speed)
{
    M_Setup("bullets");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 100.0f);
    BulletPool_FirePattern(&shooter);
    shooter.pos.x = 10.0f;
    shooter.speed1 = 3.0f;
    BulletPool_FirePattern(&shooter);
    shooter.pos.x = 100.0f;
    BulletPool_FirePattern(&shooter);
    Session_SetScoreMultiplier(1.5f);
    // 16 wide: 20 points still, and twice that at a speed of 3.
    const PHOTO_SCORE photo = PhotoScore_Take(m_Center, m_Size, m_Away);
    CHECK_EQ_INT(photo.bullets, 2);
    CHECK_EQ_INT(photo.base, 60);
    CHECK_EQ_INT(photo.score, 90);
    CHECK_EQ_INT(photo.flags, 0);
    M_Teardown();
}

TEST(bullets_near_aya_earn_the_nearby_bonus_apart_from_the_score)
{
    M_Setup("nearby");
    BULLET_SHOOTER shooter = M_Shooter(0.0f, 300.0f);
    shooter.columns = 3;
    BulletPool_FirePattern(&shooter);
    const VEC3 aya = { 0.0f, 300.0f, 0.0f };
    const PHOTO_SCORE photo = PhotoScore_Take(m_Center, m_Size, aya);
    CHECK_EQ_INT(photo.nearby, 3);
    CHECK_EQ_INT(photo.nearby_bonus, 300);
    CHECK_EQ_INT(photo.flags, PHOTO_SCORE_EMPTY | PHOTO_SCORE_NEARBY);
    CHECK_EQ_INT(photo.score, 0);
    M_Teardown();
}

TEST(a_photo_target_counts_only_inside_the_frame)
{
    ECL_BUILDER b;
    EclBuilder_Init(&b);
    const int32_t sub = EclBuilder_BeginSub(&b);
    ECL_BUILDER_INSTR(&b, sub, 0, ECL_OP_SET_PHOTO_TARGET, 0, 0);
    ECL_BUILDER_INSTR(&b, sub, 5, ECL_OP_DELETE, 0, 0);
    EclBuilder_Spawn(&b, 0, sub, m_Center.x, m_Center.y);
    m_Directory = TestDir_Prepare("count_targets");
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095PlayerData_Write(m_Directory, TH095_PLAYER_SHT_SIZE);
    ANM_BUILDER anm;
    AnmBuilder_Init(&anm);
    AnmBuilder_Add(&anm, 16, 16, "@");
    AnmBuilder_WriteFile(&anm, m_Directory, "enm1.anm");
    EclBuilder_WriteFile(&b, m_Directory, "ecl1_a.ecl");
    M_Begin();
    CHECK(Result_Log(EnemyPool_Load(1, "ecl1_a.ecl"), LOG_LEVEL_ERROR));
    CHECK(Result_Log(EnemyPool_Register(), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(PhotoScore_CountTargets(m_Center, m_Size), 0);
    Chain_RunCalc();
    CHECK(g_EnemyPool->photo_targets[0] != nullptr);
    CHECK_EQ_INT(PhotoScore_CountTargets(m_Center, m_Size), 1);
    CHECK_EQ_INT(PhotoScore_CountTargets(m_Away, m_Size), 0);
    EnemyPool_Remove();
    M_Teardown();
}
