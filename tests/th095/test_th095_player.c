#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/player.h"
#include "th095/render.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "stg/chain.h"

#include <math.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

static const VEC3 m_BulletSize = { 4.0f, 4.0f, 0.0f };

static const BUTTONS_SAMPLE m_Still = {};
static const BUTTONS_SAMPLE m_Right = { .right = true };
static const BUTTONS_SAMPLE m_UpLeft = { .up = true, .left = true };
static const BUTTONS_SAMPLE m_Aim = { .aim = true, .left = true };
static const BUTTONS_SAMPLE m_AimPhoto = {
    .aim = true,
    .photo = true,
    .left = true,
};

static RESULT M_SetupWith(const char *const case_name, const size_t sht_size)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    Th095PlayerData_Write(m_Directory, sht_size);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Render_Reset();
    MUST(PlayerCamera_Load());
    return Player_Load();
}

static void M_Setup(const char *const case_name)
{
    CHECK(Result_Log(
        M_SetupWith(case_name, TH095_PLAYER_SHT_SIZE), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PlayerCamera_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(nullptr), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Player_Remove();
    PlayerCamera_Remove();
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

// Runs calcs with input held.
static void M_Run(const int32_t calcs, const BUTTONS_SAMPLE *const input)
{
    for (int32_t i = 0; i < calcs; i++) {
        Buttons_Latch(input);
        Buttons_Update();
        Buttons_TakeLive();
        Chain_RunCalc();
    }
}

// Runs Aya through her entry, which ends in its 61st calc.
static void M_Enter(void)
{
    M_Run(61, &m_Still);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
}

TEST(loading_reads_the_speeds_the_hitbox_and_the_item_box)
{
    M_Setup("load");
    const float diagonal = (float)sin(MATH_QUARTER_PI);
    CHECK(g_Player->speed.unfocused == 5.0f);
    CHECK(g_Player->speed.focused == 2.0f);
    CHECK(g_Player->speed.diagonal == diagonal * 5.0f);
    CHECK(g_Player->speed.diagonal_focused == diagonal * 2.0f);
    CHECK(g_Player->hitbox_size.x == 2.0f);
    CHECK(g_Player->hitbox_size.y == 2.0f);
    CHECK(g_Player->hitbox_size.z == 5.0f);
    CHECK(g_Player->item_box_size.x == 8.0f);
    CHECK(g_Player->item_box_size.y == 8.0f);
    M_Teardown();
}

TEST(a_short_sht_fails_the_load)
{
    CHECK(!IS_OK(M_SetupWith("short", 0x18)));
    M_Teardown();
}

TEST(registering_adds_the_elements_and_starts_the_entry)
{
    M_Setup("register");
    // The camera's glyphs draw after Aya.
    CHECK_EQ_INT(ChainProbe_GetCalc()->next->priority, 11);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->priority, 11);
    CHECK_EQ_INT(ChainProbe_GetDraw()->next->next->priority, 18);
    CHECK_EQ_INT(g_Player->state, PLAYER_ENTERING);
    CHECK(g_Player->vm.sprite_data != nullptr);
    M_Teardown();
    CHECK(ChainProbe_GetCalc()->next == nullptr);
}

TEST(aya_rises_from_480_to_400_over_60_frames)
{
    M_Setup("entry");
    M_Run(1, &m_Still);
    CHECK(g_Player->pos.y == 480.0f);
    M_Run(30, &m_Still);
    CHECK(g_Player->pos.y == 440.0f);
    M_Run(29, &m_Still);
    CHECK_EQ_INT(g_Player->state, PLAYER_ENTERING);
    M_Run(1, &m_Still);
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    CHECK(g_Player->pos.y == 400.0f);
    CHECK(g_Player->pos.x == 0.0f);
    M_Teardown();
}

TEST(input_moves_aya_until_the_edge_of_the_play_area)
{
    M_Setup("move");
    M_Enter();
    M_Run(1, &m_Right);
    CHECK(g_Player->pos.x == 5.0f);
    CHECK_EQ_INT(g_Player->direction, PLAYER_DIRECTION_RIGHT);
    // The hitbox moved with her: a bullet that would touch it at x 0 misses.
    const VEC3 behind = { -1.5f, 400.0f, 0.0f };
    CHECK(!Player_HitIfTouching(behind, m_BulletSize));
    M_Run(40, &m_Right);
    CHECK(g_Player->pos.x == 184.0f);
    M_Run(1, &m_Still);
    CHECK_EQ_INT(g_Player->direction, PLAYER_DIRECTION_NONE);
    CHECK(g_Player->pos.x == 184.0f);
    M_Teardown();
}

TEST(aya_stands_still_through_a_photo_transition)
{
    M_Setup("transition");
    M_Enter();
    Anm_SetPhotoTransition(true);
    M_Run(3, &m_Right);
    CHECK(g_Player->pos.x == 0.0f);
    Anm_SetPhotoTransition(false);
    M_Run(1, &m_Right);
    CHECK(g_Player->pos.x == 5.0f);
    M_Teardown();
}

TEST(a_diagonal_step_keeps_hundredths_rounded_down)
{
    M_Setup("diagonal");
    M_Enter();
    M_Run(1, &m_UpLeft);
    const float step = (float)sin(MATH_QUARTER_PI) * 5.0f;
    CHECK(g_Player->pos.x == floorf(-step * 100.0f) / 100.0f);
    CHECK(g_Player->pos.y == floorf((400.0f - step) * 100.0f) / 100.0f);
    CHECK_EQ_INT(g_Player->direction, PLAYER_DIRECTION_UP_LEFT);
    M_Teardown();
}

TEST(aim_moves_aya_at_the_focused_speed_and_photo_slows_her_more)
{
    M_Setup("aim");
    M_Enter();
    M_Run(1, &m_Aim);
    CHECK(g_Player->pos.x == -2.0f);
    CHECK_EQ_INT(g_Player->aim, PLAYER_AIM_ON);
    CHECK(g_Player->aim_vm != 0);
    M_Run(1, &m_AimPhoto);
    CHECK(g_Player->pos.x == floorf((-2.0f - 2.0f * 0.22f) * 100.0f) / 100.0f);
    CHECK_EQ_INT(g_Player->aim, PLAYER_AIM_SLOW);
    M_Run(1, &m_Still);
    CHECK_EQ_INT(g_Player->aim, PLAYER_AIM_OFF);
    CHECK(g_Player->aim_vm == 0);
    M_Teardown();
}

TEST(a_move_scale_slows_one_step_only)
{
    M_Setup("scale");
    M_Enter();
    Player_SetMoveScale(0.25f);
    M_Run(1, &m_Right);
    CHECK(g_Player->pos.x == 1.25f);
    CHECK(g_Player->move_scale == 1.0f);
    M_Run(1, &m_Right);
    CHECK(g_Player->pos.x == 6.25f);
    M_Teardown();
}

TEST(a_bullet_off_the_hitbox_misses)
{
    M_Setup("miss");
    M_Enter();
    const VEC3 bullet = { 5.0f, 400.0f, 0.0f };
    CHECK(!Player_HitIfTouching(bullet, m_BulletSize));
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    M_Teardown();
}

TEST(a_hit_slows_the_game_and_fails_the_scene_30_frames_on)
{
    M_Setup("hit");
    M_Enter();
    const VEC3 bullet = { 3.0f, 401.0f, 0.0f };
    CHECK(Player_HitIfTouching(bullet, m_BulletSize));
    CHECK_EQ_INT(g_Player->state, PLAYER_DYING);
    CHECK(GameTime_GetSpeed() == 0.5f);
    CHECK(!Player_HitIfTouching(g_Player->pos, m_BulletSize));
    // 30 frames at half speed take 60 calcs; the next one sees them.
    M_Run(60, &m_Right);
    CHECK(!g_Player->failed);
    CHECK(g_Player->pos.x == 0.0f);
    M_Run(1, &m_Still);
    CHECK(g_Player->failed);
    CHECK(GameTime_GetSpeed() == 1.0f);
    M_Teardown();
}

TEST(a_laser_hits_aya_only_where_it_reaches_her)
{
    M_Setup("laser");
    M_Enter();
    // Down from 300 toward Aya at 400, whose hitbox reaches 2 either way.
    const VEC3 above = { 0.0f, 300.0f, 0.0f };
    CHECK(!Player_HitIfOnLaser(above, MATH_HALF_PI, 4.0f, 97.0f));
    const VEC3 beside = { 5.0f, 300.0f, 0.0f };
    CHECK(!Player_HitIfOnLaser(beside, MATH_HALF_PI, 4.0f, 200.0f));
    const VEC3 below = { 0.0f, 403.0f, 0.0f };
    CHECK(!Player_HitIfOnLaser(below, MATH_HALF_PI, 4.0f, 200.0f));
    CHECK_EQ_INT(g_Player->state, PLAYER_ALIVE);
    CHECK(Player_HitIfOnLaser(above, MATH_HALF_PI, 4.0f, 99.0f));
    CHECK_EQ_INT(g_Player->state, PLAYER_DYING);
    CHECK(!Player_HitIfOnLaser(above, MATH_HALF_PI, 4.0f, 200.0f));
    M_Teardown();
}

TEST(nothing_hits_aya_once_the_photos_are_taken)
{
    M_Setup("photos_done_hit");
    M_Enter();
    Player_FinishPhotos();
    CHECK(!Player_HitIfTouching(g_Player->pos, m_BulletSize));
    const VEC3 above = { 0.0f, 300.0f, 0.0f };
    CHECK(!Player_HitIfOnLaser(above, MATH_HALF_PI, 4.0f, 200.0f));
    CHECK_EQ_INT(g_Player->state, PLAYER_PHOTOS_DONE);
    CHECK(GameTime_GetSpeed() == 1.0f);
    M_Teardown();
}

TEST(the_camera_turns_aya_toward_its_aim_and_back_to_idle)
{
    M_Setup("camera_aim");
    M_Enter();
    Player_ShowCameraAim(3);
    CHECK_EQ_INT(g_Player->vm.script_index, 5);
    CHECK_EQ_INT(g_Player->vm.sprite, 0x18 + 3);
    Player_ShowIdle();
    CHECK_EQ_INT(g_Player->vm.script_index, 0);
    M_Teardown();
}

TEST(aya_stands_still_once_the_photos_are_taken)
{
    M_Setup("photos_done");
    M_Enter();
    Player_FinishPhotos();
    CHECK_EQ_INT(g_Player->state, PLAYER_PHOTOS_DONE);
    M_Run(3, &m_Right);
    CHECK(g_Player->pos.x == 0.0f);
    CHECK_EQ_INT(g_Player->state_timer.current, 3);
    M_Teardown();
}

static int32_t m_PhotosDoneFrames[4];
static int32_t m_PhotosDoneCalls;

static void M_RecordPhotosDone(const int32_t frame)
{
    if (m_PhotosDoneCalls < 4) {
        m_PhotosDoneFrames[m_PhotosDoneCalls] = frame;
    }
    m_PhotosDoneCalls++;
}

TEST(each_update_after_the_photos_passes_the_frame_before_it_ticks)
{
    CHECK(Result_Log(
        M_SetupWith("photos_done_fn", TH095_PLAYER_SHT_SIZE), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PlayerCamera_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(M_RecordPhotosDone), LOG_LEVEL_ERROR));
    m_PhotosDoneCalls = 0;
    M_Enter();
    CHECK_EQ_INT(m_PhotosDoneCalls, 0);
    Player_FinishPhotos();
    M_Run(3, &m_Still);
    CHECK_EQ_INT(m_PhotosDoneCalls, 3);
    CHECK_EQ_INT(m_PhotosDoneFrames[0], 0);
    CHECK_EQ_INT(m_PhotosDoneFrames[1], 1);
    CHECK_EQ_INT(m_PhotosDoneFrames[2], 2);
    M_Teardown();
}

TEST(failing_the_scene_marks_it_failed_without_a_hit)
{
    M_Setup("fail");
    Player_Fail();
    CHECK(g_Player->failed);
    CHECK_EQ_INT(g_Player->state, PLAYER_ENTERING);
    M_Teardown();
}

TEST(a_point_a_hair_left_of_the_middle_lands_on_the_screen_middle)
{
    const VEC3 pos = { -0x1.000004p-16f, 0.0f, 0.0f };
    CHECK(Player_ToScreen(pos).x == 320.0f);
}
