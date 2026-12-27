#include "tests/gfx_recorder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th095/th095_anm_builder.h"
#include "tests/th095/th095_data.h"
#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/result_menu.h"

#include "core/base/memory.h"

// pause.anm's scripts.
#define M_PAUSE_SCRIPTS 21

static const TH095_DATA_FILE m_Version = { "th095_0102a.ver", "0102a" };
static char *m_Directory;

static const BUTTONS_SAMPLE m_None = {};
static const BUTTONS_SAMPLE m_Down = { .down = true };

// Writes pause.anm with its 21 scripts and loads it.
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
    GfxRecorder_Start();
    CHECK(Result_Log(Th095Data_Mount(m_Directory), LOG_LEVEL_ERROR));
    GameTime_Resume();
    Anm_Init(&g_HeapAllocator);
    CHECK(Result_Log(ResultMenu_Load(), LOG_LEVEL_ERROR));
}

static void M_Teardown(void)
{
    ResultMenu_Remove();
    Anm_Shutdown();
    Th095Data_Unmount();
    GfxRecorder_Stop();
    GameTime_Resume();
    Mem_Free(m_Directory);
}

// Runs a frame of the menu's cursor with input held, and returns whether
// the menu ignored it.
static bool M_Run(const BUTTONS_SAMPLE *const input)
{
    Buttons_Latch(input);
    Buttons_Update();
    const bool ignored = ResultMenu_UpdateCursor();
    ResultMenu_Step();
    return ignored;
}

TEST(a_menu_runs_at_full_speed_until_it_closes)
{
    M_Setup("speed");
    GameTime_SlowDown(0.5f);
    ResultMenu_Open(RESULT_MENU_PAUSE, 0, 3);
    CHECK(GameTime_GetSpeed() == 1.0f);
    ResultMenu_Close();
    CHECK(GameTime_GetSpeed() == 0.5f);
    M_Teardown();
}

TEST(the_cursor_waits_10_frames_and_skips_the_disabled_choice)
{
    M_Setup("cursor");
    ResultMenu_Open(RESULT_MENU_CLEARED, 0, 4);
    ResultMenu_DisableChoice(1);
    ResultMenu_Step();
    for (int32_t i = 1; i < 10; i++) {
        CHECK(M_Run(&m_None));
    }
    CHECK_EQ_INT(ResultMenu_GetChoice(), 0);
    CHECK(!M_Run(&m_Down));
    CHECK_EQ_INT(ResultMenu_GetChoice(), 2);
    ResultMenu_Choose(3);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 3);
    CHECK_EQ_INT(ResultMenu_GetFrames(), 0);
    M_Teardown();
}

TEST(a_reopened_menu_keeps_the_speed_and_waits_again)
{
    M_Setup("reopen");
    GameTime_SlowDown(0.5f);
    ResultMenu_Open(RESULT_MENU_FAILED, 0, 3);
    ResultMenu_Step();
    for (int32_t i = 1; i < 12; i++) {
        M_Run(&m_None);
    }
    ResultMenu_Reopen(RESULT_MENU_FAILED, 2, 3);
    CHECK(GameTime_GetSpeed() == 1.0f);
    CHECK_EQ_INT(ResultMenu_GetChoice(), 2);
    CHECK_EQ_INT(ResultMenu_GetFrames(), 0);
    ResultMenu_Step();
    CHECK(M_Run(&m_Down));
    CHECK_EQ_INT(ResultMenu_GetChoice(), 2);
    ResultMenu_Close();
    CHECK(GameTime_GetSpeed() == 0.5f);
    M_Teardown();
}
