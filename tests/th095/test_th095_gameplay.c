#include "tests/chain_probe.h"
#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "tests/th095/th095_ecl_builder.h"
#include "tests/th095/th095_player_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/enemy/pool.h"
#include "th095/game_time.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/scenes/gameplay.h"
#include "th095/session.h"
#include "th095/sound.h"
#include "th095/stage.h"

#include "core/base/color.h"
#include "core/base/memory.h"
#include "stg/chain.h"

#include <string.h>

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };

// Writes name: a chain of count ANMs, each with its own texture.
static void M_WriteAnm(
    const char *const directory, const char *const name, const int32_t count)
{
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    for (int32_t i = 0; i < count; i++) {
        AnmBuilder_Add(&builder, 16, 16, "@");
    }
    AnmBuilder_WriteFile(&builder, directory, name);
}

// Writes world01.std: no objects, no instances and a script that stops,
// with stage.anm as its ANM file.
static void M_WriteStd(const char *const directory)
{
    uint8_t std[0x120] = {};
    const int32_t instances = 0x100;
    const int32_t script = 0x110;
    const int16_t none = -1;
    memcpy(&std[4], &instances, 4);
    memcpy(&std[8], &script, 4);
    memcpy(&std[0x10], "stage.anm", 9);
    memcpy(&std[instances], &none, 2);
    const int16_t stop_size = 8;
    memcpy(&std[script + 6], &stop_size, 2);
    memset(&std[script + stop_size], 0xff, 4);
    Th095Data_WriteFile(directory, "world01.std", std, sizeof(std));
}

TEST(the_timer_counts_from_1_in_the_calc_that_begins_the_scene)
{
    GameTime_Resume();
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    CHECK_EQ_INT(g_Gameplay->timer.current, 0);
    CHECK(g_SceneGameplay.update() == CHAIN_CONTINUE);
    CHECK_EQ_INT(g_Gameplay->timer.current, 1);
    CHECK(g_SceneGameplay.update() == CHAIN_CONTINUE);
    CHECK_EQ_INT(g_Gameplay->timer.current, 2);
}

TEST(a_new_scene_starts_its_timer_again)
{
    GameTime_Resume();
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    g_SceneGameplay.update();
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    CHECK_EQ_INT(g_Gameplay->timer.current, 0);
}

TEST(the_end_stops_the_music_unless_a_retry_restarts_the_run)
{
    GameTime_Resume();
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    Sound_Reset();
    Session_SetRestarted(true);
    g_SceneGameplay.end(SCENE_GAMEPLAY);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
    Session_SetRestarted(false);
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    g_SceneGameplay.end(SCENE_TITLE);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_STOP);
}

TEST(a_scene_from_the_menus_starts_on_black)
{
    GameTime_Resume();
    Render_SetClearColor(COLOR_ARGB(0xff, 0xa0, 0xb0, 0xa0));
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    CHECK_EQ_INT(Render_GetClearColor(), COLOR_ARGB(0xff, 0x00, 0x00, 0x00));
}

TEST(the_end_leaves_no_stage)
{
    GameTime_Resume();
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    g_SceneGameplay.end(SCENE_SELECT);
    CHECK(g_Stage == nullptr);
}

// Also checks that the scene's recording takes the play buttons from the
// calc that ends the load.
TEST(the_stage_runs_after_a_calc_per_texture_of_its_anm_and_the_enemies)
{
    char *const directory = TestDir_Prepare("load");
    Th095Data_WriteArchive(directory, &m_Version, 1);
    M_WriteStd(directory);
    M_WriteAnm(directory, "stage.anm", 1);
    M_WriteAnm(directory, "front.anm", 1);
    M_WriteAnm(directory, "pause.anm", 1);
    M_WriteAnm(directory, "enm2.anm", 2);
    ECL_BUILDER ecl;
    EclBuilder_Init(&ecl);
    EclBuilder_WriteFile(&ecl, directory, "ecl2_a.ecl");
    Th095PlayerData_Write(directory, TH095_PLAYER_SHT_SIZE);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetScene(0, 1);
    Sound_Reset();
    CHECK(Result_Log(Gameplay_Load(), LOG_LEVEL_ERROR));
    const BUTTONS_SAMPLE photo = { .photo = true };
    Buttons_Latch(&photo);
    Buttons_Update();
    for (int32_t i = 0; i < 4; i++) {
        Chain_RunCalc();
    }
    CHECK(ChainProbe_GetDraw()->next == nullptr);
    CHECK_EQ_INT(g_PlayButtons->word, 0);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_KEEP);
    Chain_RunCalc();
    CHECK(ChainProbe_GetDraw()->next != nullptr);
    CHECK_EQ_INT(g_PlayButtons->word, BUTTONS_MASK_photo);
    CHECK_EQ_INT(g_SoundEvents->music, SOUND_MUSIC_PLAY);
    CHECK_EQ_STR(g_SoundEvents->music_path, "bgm/th095_01.wav");
    // The run starts with the load, so the begin keeps what the scripts
    // set meanwhile.
    Session_SetScoreMultiplier(3.5f);
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    CHECK(g_Session->score_multiplier == 3.5f);
    g_SceneGameplay.end(SCENE_SELECT);
    CHECK(Anm_GetFile(ENEMY_POOL_ANM_SLOT) == nullptr);
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(directory);
}

TEST(a_failed_scene_stops_the_calcs_and_its_timer)
{
    char *const directory = TestDir_Prepare("failed");
    Th095Data_WriteArchive(directory, &m_Version, 1);
    Th095PlayerData_Write(directory, TH095_PLAYER_SHT_SIZE);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(PlayerCamera_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Load(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(PlayerCamera_Register(), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Player_Register(nullptr), LOG_LEVEL_ERROR));
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    // Aya's entry ends in its 61st calc; the hit's 30 frames at half speed
    // take 60 more, and the next calc marks the scene failed.
    for (int32_t i = 0; i < 61; i++) {
        Chain_RunCalc();
    }
    const VEC3 size = { 4.0f, 4.0f, 0.0f };
    CHECK(Player_HitIfTouching(g_Player->pos, size));
    for (int32_t i = 0; i < 61; i++) {
        CHECK(g_SceneGameplay.update() == CHAIN_CONTINUE);
        Chain_RunCalc();
    }
    CHECK(g_Player->failed);
    const int32_t frames = g_Gameplay->timer.current;
    CHECK(g_SceneGameplay.update() == CHAIN_STOP);
    CHECK_EQ_INT(g_Gameplay->timer.current, frames);
    g_SceneGameplay.end(SCENE_SELECT);
    CHECK(!g_Player->failed);
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(directory);
}

TEST(the_scene_stops_30_frames_after_its_last_photo)
{
    char *const directory = TestDir_Prepare("photos_done");
    Th095Data_WriteArchive(directory, &m_Version, 1);
    M_WriteStd(directory);
    M_WriteAnm(directory, "stage.anm", 1);
    M_WriteAnm(directory, "front.anm", 1);
    M_WriteAnm(directory, "pause.anm", 1);
    M_WriteAnm(directory, "enm2.anm", 2);
    ECL_BUILDER ecl;
    EclBuilder_Init(&ecl);
    EclBuilder_WriteFile(&ecl, directory, "ecl2_a.ecl");
    Th095PlayerData_Write(directory, TH095_PLAYER_SHT_SIZE);
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Session_SetScene(0, 1);
    CHECK(Result_Log(Gameplay_Load(), LOG_LEVEL_ERROR));
    // The load takes 5 calcs and Aya's entry ends in its 61st.
    for (int32_t i = 0; i < 5 + 61; i++) {
        Chain_RunCalc();
    }
    Player_FinishPhotos();
    // Aya's calc ends the scene at frame 30 of her state, after the
    // gameplay update of that calc.
    for (int32_t i = 0; i < 30; i++) {
        CHECK(g_SceneGameplay.update() == CHAIN_CONTINUE);
        Chain_RunCalc();
    }
    CHECK(!g_Gameplay->photos_done);
    CHECK(g_SceneGameplay.update() == CHAIN_CONTINUE);
    Chain_RunCalc();
    CHECK(g_Gameplay->photos_done);
    CHECK(g_SceneGameplay.update() == CHAIN_STOP);
    g_SceneGameplay.end(SCENE_SELECT);
    Chain_Shutdown();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    Mem_Free(directory);
}
