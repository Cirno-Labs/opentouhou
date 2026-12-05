#include "tests/gfx_recorder.h"
#include "tests/scene_test.h"
#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th06/anm_builder.h"
#include "tests/th06/fakes/fake.h"
#include "tests/th06/th06_data.h"
#include "th06/buttons.h"
#include "th06/game.h"
#include "th06/game_manager.h"
#include "th06/saves.h"
#include "th06/scene.h"
#include "th06/session.h"
#include "th06/settings.h"
#include "th06/sound.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/image.h"
#include "core/io/file.h"
#include "core/io/writer.h"

static const char *const m_AnmFiles[] = {
    "data/text.anm",     "data/ascii.anm",    "data/asciis.anm",
    "data/capture.anm",  "data/title01.anm",  "data/title02.anm",
    "data/title03.anm",  "data/title04.anm",  "data/title01s.anm",
    "data/title04s.anm", "data/select01.anm", "data/select02.anm",
    "data/select03.anm", "data/select04.anm", "data/select05.anm",
    "data/slpl00a.anm",  "data/slpl00b.anm",  "data/slpl01a.anm",
    "data/slpl01b.anm",  "data/replay00.anm",
};

static const BUTTONS_SAMPLE m_NoInput;
static char *m_Directory;

static void M_WriteImage(const char *const name)
{
    IMAGE image = Image_Create(4, 4, &g_HeapAllocator);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    size_t size;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Th06Data_WriteFile(m_Directory, name, bytes, size);
    Allocator_Free(&g_HeapAllocator, bytes, size);
    Image_Free(&image);
}

static void M_WriteData(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th06Data_WriteArchives(m_Directory, -1);
    char *const title = TestDir_Join(m_Directory, "data/title");
    CHECK(Result_Log(File_MakeDir(title), LOG_LEVEL_ERROR));
    Mem_Free(title);
    for (size_t i = 0; i < sizeof(m_AnmFiles) / sizeof(m_AnmFiles[0]); i++) {
        ANM_BUILDER builder;
        AnmBuilder_Init(&builder, 32, 32);
        builder.blank_texture = true;
        AnmBuilder_AddSprite(&builder, 0, 0.0f, 0.0f, 16.0f, 16.0f);
        uint8_t bytes[ANM_BUILDER_MAX_SIZE];
        const size_t size = AnmBuilder_Build(&builder, bytes);
        Th06Data_WriteFile(m_Directory, m_AnmFiles[i], bytes, size);
    }
    M_WriteImage("data/title/title00.jpg");
    M_WriteImage("data/title/select00.jpg");
}

static void M_Setup(const char *const case_name)
{
    M_WriteData(case_name);
    CHECK(Result_Log(Th06Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GfxRecorder_Start();
    Settings_Reset();
    Saves_Load();
    Sound_Reset();
    fake_GameManager = (FAKE_GAME_MANAGER) {};
    CHECK(Result_Log(Game_Init(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    Game_Shutdown();
    Saves_Free();
    GfxRecorder_Stop();
    Th06Data_Unmount();
    Sound_Reset();
    Mem_Free(m_Directory);
}

static int32_t M_CountCalcs(const int16_t priority)
{
    int32_t count = 0;
    for (const CHAIN_ELEM *elem = g_Chain->calc.next; elem != nullptr;
         elem = elem->next) {
        count += elem->priority == priority;
    }
    return count;
}

static bool M_TitleRuns(void)
{
    return M_CountCalcs(2) != 0;
}

// Runs a tick within a frame, as the shell does.
static bool M_Tick(const BUTTONS_SAMPLE *const input)
{
    Gfx_BeginTick((GFX_COLOR) {});
    const bool running = Game_Tick(input);
    Gfx_EndTick();
    return running;
}

TEST(boot_goes_to_title)
{
    M_Setup("boot");
    CHECK(M_Tick(&m_NoInput));
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(M_TitleRuns());
    M_Teardown();
}

TEST(title_goes_to_gameplay)
{
    M_Setup("gameplay");
    M_Tick(&m_NoInput);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_GAMEPLAY);
    CHECK(M_Tick(&m_NoInput));
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(fake_GameManager.register_count, 1);
    M_Teardown();
}

TEST(pause_is_pushed_over_gameplay_after_ascii)
{
    M_Setup("pause");
    M_Tick(&m_NoInput);
    SceneTest_Push(&g_SceneFlow, SCENE_PAUSE);
    CHECK_EQ_INT(M_CountCalcs(1), 1);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_GAMEPLAY);
    M_Tick(&m_NoInput);
    fake_GameManager.state.mode.pause = GAME_MANAGER_PAUSE_OPENING;
    SceneTest_Push(&g_SceneFlow, SCENE_MUSIC_ROOM);
    CHECK_EQ_INT(M_CountCalcs(2), 0);
    SceneTest_Push(&g_SceneFlow, SCENE_PAUSE);
    SceneTest_Push(&g_SceneFlow, SCENE_PAUSE);
    CHECK_EQ_INT(M_CountCalcs(1), 2);
    CHECK(M_Tick(&m_NoInput));
    CHECK_EQ_INT(M_CountCalcs(1), 2);
    fake_GameManager.state.mode.pause = GAME_MANAGER_PAUSE_NONE;
    M_Tick(&m_NoInput);
    CHECK_EQ_INT(M_CountCalcs(1), 1);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    M_Teardown();
}

TEST(gameplay_next_stage_reregisters)
{
    M_Setup("next_stage");
    M_Tick(&m_NoInput);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_GAMEPLAY);
    M_Tick(&m_NoInput);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_NEXT_STAGE);
    CHECK(M_Tick(&m_NoInput));
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(fake_GameManager.remove_count, 1);
    CHECK_EQ_INT(fake_GameManager.register_count, 2);
    M_Teardown();
}

TEST(the_next_stage_ends_and_begins_gameplay_as_the_next_stage)
{
    M_Setup("next_stage_request");
    M_Tick(&m_NoInput);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_GAMEPLAY);
    M_Tick(&m_NoInput);
    CHECK(!fake_GameManager.register_next_stage);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_NEXT_STAGE);
    M_Tick(&m_NoInput);
    CHECK(fake_GameManager.remove_next_stage);
    CHECK(fake_GameManager.register_next_stage);
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    M_Teardown();
}

// Stops the calc while the continue menu is open, as th06/game_manager does.
static CHAIN_STATUS M_FreezeForMenu(void *const arg)
{
    return g_GameManager->mode.in_continue_menu ? CHAIN_STOP : CHAIN_CONTINUE;
}

TEST(a_clear_in_the_frame_of_the_last_death_adds_its_bonus_after_the_menu)
{
    M_Setup("death_clear");
    M_Tick(&m_NoInput);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_GAMEPLAY);
    M_Tick(&m_NoInput);
    CHAIN_ELEM freeze;
    Chain_InitElem(&freeze, M_FreezeForMenu, nullptr);
    CHECK(Result_Log(Chain_AddCalc(&freeze, 4), LOG_LEVEL_ERROR));
    Session_SetStage(1);
    Session_SetDifficulty(1);
    Session_SetPower(0);
    SESSION session = *g_Session;
    session.player.graze = 0;
    session.player.point_items = 1;
    session.run.start_lives = 2;
    Session_Restore(&session);
    const uint32_t score = g_Session->score.value;
    const int32_t menus = M_CountCalcs(1);
    const int32_t bonuses = M_CountCalcs(11);
    // The player sets the flag on its last death, then the gui clears the
    // stage in the same calc.
    GameManager_OpenContinueMenu();
    SceneTest_Push(&g_SceneFlow, SCENE_BONUS);
    CHECK(M_Tick(&m_NoInput));
    CHECK_EQ_INT(M_CountCalcs(1), menus + 1);
    CHECK_EQ_INT(M_CountCalcs(11), bonuses + 1);
    CHECK_EQ_INT(g_Session->score.value, score);
    Session_SetPractice(true);
    CHECK(M_Tick(&m_NoInput));
    CHECK(!g_GameManager->mode.in_continue_menu);
    CHECK_EQ_INT(g_Session->score.value, score + 1000);
    Chain_Remove(&freeze);
    M_Teardown();
}

TEST(reset_starts_again_from_boot)
{
    M_Setup("reset");
    M_Tick(&m_NoInput);
    SceneTest_SwitchTo(&g_SceneFlow, SCENE_RESET);
    CHECK(M_Tick(&m_NoInput));
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_NONE);
    CHECK(M_Tick(&m_NoInput));
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(M_TitleRuns());
    M_Teardown();
}

TEST(a_switch_clears_the_buttons)
{
    M_Setup("buttons");
    M_Tick(&m_NoInput); // boot to title

    BUTTONS_SAMPLE input = {};
    input.shoot = true;
    M_Tick(&input); // no switch this calc
    CHECK(g_Buttons->held.shoot);

    SceneTest_SwitchTo(&g_SceneFlow, SCENE_GAMEPLAY);
    M_Tick(&input); // switches to gameplay
    CHECK(!g_Buttons->held.shoot);
    CHECK_EQ_INT(g_Buttons->word, 0);
    M_Teardown();
}

TEST(a_tick_counts_the_measured_tick_rate)
{
    M_Setup("tick_rate");
    Saves_ResetFrames();
    fake_GameManager.state.mode.playing = true;
    M_Tick(&m_NoInput);
    CHECK(Saves_GetClock()->expected_frames == 0.0f);
    g_FakeShell.tick_rate_measured = true;
    g_FakeShell.tick_rate = 45.0f;
    M_Tick(&m_NoInput);
    CHECK(!g_FakeShell.tick_rate_measured);
    CHECK(Saves_GetClock()->expected_frames == 60.0f);
    CHECK(Saves_GetClock()->achieved_frames == 48.0f);
    fake_GameManager.state.mode.playing = false;
    Saves_ResetFrames();
    M_Teardown();
}
