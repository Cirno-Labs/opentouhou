#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/progress.h"
#include "th095/result_menu.h"
#include "th095/scenes/pause.h"
#include "th095/session.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "stg/chain.h"

#include <SDL3/SDL.h>
#include <string.h>

// pause.anm's scripts.
#define M_PAUSE_SCRIPTS 21

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

static const BUTTONS_SAMPLE m_None = {};
static const BUTTONS_SAMPLE m_Menu = { .menu = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Ok = { .photo = true };

static RESULT M_BeginHeld(const SCENE from)
{
    return OK;
}

static CHAIN_STATUS M_UpdateHeld(void)
{
    return CHAIN_CONTINUE;
}

// Stands for the stopped scene below the menu, and for the scenes that
// retry and quit switch to.
static const SCENE_STRATEGY m_Held = {
    .begin = M_BeginHeld,
    .update = M_UpdateHeld,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = &m_Held,
    [SCENE_OPTIONS] = &m_Held,
    [SCENE_GAMEPLAY] = &m_Held,
    [SCENE_PAUSE] = &g_ScenePause,
};

// Retry switches to the options so that the test tells it from quit.
static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_SCENE_FAILED, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_RETRY_SCENE, .switch_to = SCENE_OPTIONS },
        { .on = SCENE_EVENT_QUIT_SCENE, .switch_to = SCENE_TITLE }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_SCENE, .pop = true }),
};

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_GAMEPLAY,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

// Writes pause.anm with its 21 scripts and sprt/help.txt with three
// labels of group 0 around one of group 1, loads pause.anm and begins the
// stopped scene.
static void M_Setup(const char *const case_name)
{
    m_Directory = TestDir_Prepare(case_name);
    Th095Data_WriteArchive(m_Directory, &m_Version, 1);
    ANM_BUILDER builder;
    AnmBuilder_Init(&builder);
    ANM_BUILDER_ANM *const anm = AnmBuilder_Add(&builder, 16, 16, "@");
    for (int32_t i = 0; i < M_PAUSE_SCRIPTS; i++) {
        AnmBuilder_End(anm, AnmBuilder_BeginScript(anm, i));
    }
    AnmBuilder_WriteFile(&builder, m_Directory, "pause.anm");
    static const char help[] =
        "# labels\r\n"
        "level:0\r\nA\r\nB\r\n"
        "level:1\r\nC\r\nD\r\n"
        "level:0\r\nE\r\nF\r\n"
        "level:0\r\nG\r\nH\r\n"
        "end\r\n"
        "level:0\r\nI\r\nJ\r\n";
    char *const sprt = Str_Format("%s/sprt", m_Directory);
    SDL_CreateDirectory(sprt);
    Mem_Free(sprt);
    Th095Data_WriteFile(m_Directory, "sprt/help.txt", help, strlen(help));
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Chain_Init();
    Anm_Init(&g_HeapAllocator);
    Session_Reset();
    Progress_Reset();
    CHECK(Result_Log(ResultMenu_Load(), LOG_LEVEL_ERROR));
    CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
}

static void M_Teardown(void)
{
    Chain_Shutdown();
    ResultMenu_Remove();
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
        Chain_RunCalc();
    }
}

TEST(menu_pauses_at_full_speed_and_resumes_8_frames_after_menu_again)
{
    M_Setup("pause");
    GameTime_SlowDown(0.25f);
    Scene_Notify(SCENE_EVENT_PAUSE);
    M_Run(1, &m_None);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(GameTime_GetSpeed() == 1.0f);
    // The menu ignores its first 10 frames.
    M_Run(1, &m_Menu);
    M_Run(8, &m_None);
    M_Run(1, &m_Menu);
    M_Run(7, &m_None);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    M_Run(1, &m_None);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(GameTime_GetSpeed() == 0.25f);
    M_Teardown();
}

TEST(retry_in_the_pause_menu_keeps_the_scene_held_until_the_switch)
{
    M_Setup("pause_retry");
    Scene_Notify(SCENE_EVENT_PAUSE);
    M_Run(10, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_IsSwitching());
    CHECK(g_Session->restarted);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
    M_Teardown();
}

TEST(quit_in_the_failed_menu_returns_to_the_title)
{
    M_Setup("failed_quit");
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(10, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_Ok);
    M_Run(8, &m_None);
    CHECK(!g_Session->restarted);
    CHECK(Scene_Apply() == SCENE_APPLY_SWITCHED);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    M_Teardown();
}

TEST(the_failed_menu_shows_the_next_of_the_files_labels)
{
    M_Setup("labels");
    // The cursor stands on the last of group 0's three labels.
    Progress_TakeNextLabel(0, 10);
    Progress_TakeNextLabel(0, 10);
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(1, &m_None);
    // The menu took the last label and moved the cursor back to the first.
    CHECK_EQ_INT(Progress_TakeNextLabel(0, 10), 0);
    M_Teardown();
}

TEST(save_replay_in_the_failed_menu_opens_the_slots_until_cancel)
{
    M_Setup("failed_save");
    Scene_Notify(SCENE_EVENT_SCENE_FAILED);
    M_Run(10, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_None);
    M_Run(1, &m_Down);
    M_Run(1, &m_Ok);
    M_Run(9, &m_None);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_Apply() == SCENE_APPLY_NOTHING);
    M_Run(1, &m_Menu);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 2);
    CHECK_EQ_INT(ResultMenu_GetFrames(), 1);
    M_Teardown();
}
