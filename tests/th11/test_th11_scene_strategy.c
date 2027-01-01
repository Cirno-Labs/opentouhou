#include "tests/test.h"
#include "th11/chain.h"
#include "th11/scene_strategy.h"

#include <string.h>

// SCENE_ONCE has no update.
enum SCENE : int32_t {
    SCENE_MENU = 1,
    SCENE_PAUSE,
    SCENE_ONCE,
    SCENE_COUNT,
};

// Logs "iX" for each init, "+X" for each begin, "bX" for each begin_calc,
// "uX" for each update and "-X" for each end, X naming the scene.
static char m_Log[64];
static SCENE m_FailingInit;
static SCENE m_FailingBegin;
static SCENE m_From;
static SCENE m_Next;
static bool m_EndsInUpdate;
static bool m_RemovesItself;
static bool m_UpdatesTop;

static RESULT M_InitMenu(void);
static RESULT M_BeginMenu(SCENE from);
static void M_EndMenu(SCENE next);
static RESULT M_InitPause(void);
static RESULT M_BeginPause(SCENE from);
static void M_EndPause(SCENE next);
static RESULT M_InitOnce(void);
static RESULT M_BeginOnce(SCENE from);
static void M_EndOnce(SCENE next);
static CHAIN_STATUS M_UpdateMenu(void);
static CHAIN_STATUS M_UpdatePause(void);
static void M_BeginCalcPause(void);
static void M_BeginCalcMenu(void);
static void M_DrawMenu(void);
static void M_DrawPause(void);

static const SCENE_STRATEGY m_Menu = {
    .init = M_InitMenu,
    .begin = M_BeginMenu,
    .update = M_UpdateMenu,
    .end = M_EndMenu,
    .calc_priority = 2,
};

static const SCENE_STRATEGY m_Pause = {
    .init = M_InitPause,
    .begin = M_BeginPause,
    .update = M_UpdatePause,
    .begin_calc = M_BeginCalcPause,
    .end = M_EndPause,
    .calc_priority = 1,
};

static const SCENE_STRATEGY m_Once = {
    .init = M_InitOnce,
    .begin = M_BeginOnce,
    .end = M_EndOnce,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_MENU] = &m_Menu,
    [SCENE_PAUSE] = &m_Pause,
    [SCENE_ONCE] = &m_Once,
};

static const SCENE_STRATEGY m_DrawnMenu = {
    .begin = M_BeginMenu,
    .update = M_UpdateMenu,
    .begin_calc = M_BeginCalcMenu,
    .draw = M_DrawMenu,
    .end = M_EndMenu,
    .calc_priority = 2,
    .draw_priority = 1,
};

static const SCENE_STRATEGY m_DrawnPause = {
    .begin = M_BeginPause,
    .update = M_UpdatePause,
    .begin_calc = M_BeginCalcPause,
    .draw = M_DrawPause,
    .end = M_EndPause,
    .calc_priority = 1,
    .draw_priority = 2,
};

static void M_Log(const char sign, const char name)
{
    const size_t length = strlen(m_Log);
    m_Log[length] = sign;
    m_Log[length + 1] = name;
    m_Log[length + 2] = '\0';
}

#define M_SCENE(name_, letter_, scene_)                                        \
    static RESULT M_Init##name_(void)                                          \
    {                                                                          \
        M_Log('i', letter_);                                                   \
        return m_FailingInit == scene_ ? FAIL("init") : OK;                    \
    }                                                                          \
    static RESULT M_Begin##name_(const SCENE from)                             \
    {                                                                          \
        M_Log('+', letter_);                                                   \
        m_From = from;                                                         \
        return m_FailingBegin == scene_ ? FAIL("begin") : OK;                  \
    }                                                                          \
    static void M_End##name_(const SCENE next)                                 \
    {                                                                          \
        M_Log('-', letter_);                                                   \
        m_Next = next;                                                         \
    }

M_SCENE(Menu, 'M', SCENE_MENU)
M_SCENE(Pause, 'U', SCENE_PAUSE)
M_SCENE(Once, 'O', SCENE_ONCE)

static CHAIN_STATUS M_UpdateMenu(void)
{
    M_Log('u', 'M');
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdatePause(void)
{
    M_Log('u', 'U');
    if (m_UpdatesTop) {
        SceneStrategy_UpdateTop();
    }
    if (m_EndsInUpdate) {
        SceneStrategy_End(SCENE_MENU);
        M_Log('.', 'U');
    }
    return m_RemovesItself ? CHAIN_REMOVE : CHAIN_CONTINUE;
}

static void M_BeginCalcPause(void)
{
    M_Log('b', 'U');
}

static void M_BeginCalcMenu(void)
{
    M_Log('b', 'M');
}

static void M_DrawMenu(void)
{
    M_Log('d', 'M');
}

static void M_DrawPause(void)
{
    M_Log('d', 'U');
}

static void M_Setup(void)
{
    Chain_Init();
    m_Log[0] = '\0';
    m_FailingInit = (SCENE)0;
    m_FailingBegin = (SCENE)0;
    m_EndsInUpdate = false;
    m_RemovesItself = false;
    m_UpdatesTop = false;
    CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
    m_Log[0] = '\0';
}

TEST(init_runs_in_order_and_stops_at_a_failure)
{
    Chain_Init();
    m_Log[0] = '\0';
    m_FailingInit = SCENE_PAUSE;
    const bool ok = IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT));
    m_FailingInit = (SCENE)0;
    CHECK(!ok);
    CHECK_EQ_STR(m_Log, "iMiU");
    Chain_Shutdown();
}

TEST(a_scene_that_updates_begins_and_ends_on_the_chain)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Menu, SCENE_ONCE)));
    CHECK_EQ_STR(m_Log, "+M");
    CHECK_EQ_INT(m_From, SCENE_ONCE);
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "+MuM");
    SceneStrategy_End(SCENE_PAUSE);
    CHECK_EQ_STR(m_Log, "+MuM-M");
    CHECK_EQ_INT(m_Next, SCENE_PAUSE);
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "+MuM-M");
    Chain_Shutdown();
}

TEST(begin_calc_runs_for_the_open_scenes_that_have_one)
{
    M_Setup();
    SceneStrategy_BeginCalc();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Menu, (SCENE)0)));
    SceneStrategy_BeginCalc();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, SCENE_MENU)));
    SceneStrategy_BeginCalc();
    CHECK_EQ_STR(m_Log, "+M+UbU");
    SceneStrategy_End(SCENE_MENU);
    SceneStrategy_BeginCalc();
    CHECK_EQ_STR(m_Log, "+M+UbU-U");
    Chain_Shutdown();
}

TEST(a_scene_with_no_update_begins_and_ends_at_once)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Once, SCENE_MENU)));
    SceneStrategy_End(SCENE_MENU);
    CHECK_EQ_STR(m_Log, "+O-O");
    CHECK_EQ_INT(m_Next, SCENE_MENU);
    Chain_Shutdown();
}

TEST(a_scene_ended_in_its_update_ends_as_the_update_returns)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Menu, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, SCENE_MENU)));
    m_EndsInUpdate = true;
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "+M+UuU.U-UuM");
    CHECK_EQ_INT(m_Next, SCENE_MENU);
    Chain_Shutdown();
}

TEST(update_top_runs_the_top_scene_at_once)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Menu, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, SCENE_MENU)));
    SceneStrategy_UpdateTop();
    CHECK_EQ_STR(m_Log, "+M+UuU");
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "+M+UuUuUuM");
    Chain_Shutdown();
}

TEST(update_top_does_nothing_while_the_top_scene_updates)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, (SCENE)0)));
    m_UpdatesTop = true;
    SceneStrategy_UpdateTop();
    CHECK_EQ_STR(m_Log, "+UuU");
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "+UuUuU");
    Chain_Shutdown();
}

TEST(a_scene_ended_in_update_top_ends_there)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Menu, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, SCENE_MENU)));
    m_EndsInUpdate = true;
    SceneStrategy_UpdateTop();
    CHECK_EQ_STR(m_Log, "+M+UuU.U-U");
    CHECK_EQ_INT(m_Next, SCENE_MENU);
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "+M+UuU.U-UuM");
    Chain_Shutdown();
}

TEST(a_scene_that_removes_itself_ends_with_no_next_scene)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, (SCENE)0)));
    m_RemovesItself = true;
    m_Next = SCENE_MENU;
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "+UuU-U");
    CHECK_EQ_INT(m_Next, 0);
    SceneStrategy_End(SCENE_MENU);
    CHECK_EQ_STR(m_Log, "+UuU-U");
    Chain_Shutdown();
}

TEST(begin_calc_is_bottom_first_and_draw_priorities_are_independent)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_DrawnMenu, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_DrawnPause, SCENE_MENU)));
    SceneStrategy_BeginCalc();
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    Chain_RunDraw();
    CHECK_EQ_STR(m_Log, "+M+UbMbUuUuMdMdU");
    SceneStrategy_End(SCENE_MENU);
    Chain_RunDraw();
    CHECK_EQ_STR(m_Log, "+M+UbMbUuUuMdMdU-UdM");
    SceneStrategy_End((SCENE)0);
    Chain_Shutdown();
}

TEST(ending_in_update_removes_the_scene_draw_before_the_draw_pass)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_DrawnMenu, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_DrawnPause, SCENE_MENU)));
    m_EndsInUpdate = true;
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    Chain_RunDraw();
    CHECK_EQ_STR(m_Log, "+M+UuU.U-UuMdM");
    SceneStrategy_End((SCENE)0);
    Chain_Shutdown();
}

TEST(pausing_suppresses_scene_updates_without_suppressing_draw)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_DrawnMenu, (SCENE)0)));
    Chain_SetPaused(true);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    Chain_RunDraw();
    CHECK_EQ_STR(m_Log, "+MdM");
    Chain_SetPaused(false);
    CHECK(Chain_RunCalc() == CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(m_Log, "+MdMuM");
    SceneStrategy_End((SCENE)0);
    Chain_Shutdown();
}

TEST(a_failed_begin_is_returned_and_its_cleanup_runs_once)
{
    M_Setup();
    m_FailingBegin = SCENE_PAUSE;
    CHECK(!Result_Ignore(SceneStrategy_Begin(&m_Pause, SCENE_MENU)));
    CHECK_EQ_STR(m_Log, "+U");
    SceneStrategy_End(SCENE_MENU);
    CHECK_EQ_STR(m_Log, "+U-U");
    m_FailingBegin = (SCENE)0;
    CHECK(IS_OK(SceneStrategy_Begin(&m_Menu, (SCENE)0)));
    SceneStrategy_End((SCENE)0);
    CHECK_EQ_STR(m_Log, "+U-U+M-M");
    Chain_Shutdown();
    CHECK_EQ_STR(m_Log, "+U-U+M-M");
}

TEST(a_failed_begin_without_update_can_still_be_closed)
{
    M_Setup();
    m_FailingBegin = SCENE_ONCE;
    CHECK(!Result_Ignore(SceneStrategy_Begin(&m_Once, SCENE_MENU)));
    SceneStrategy_End(SCENE_MENU);
    CHECK_EQ_STR(m_Log, "+O-O");
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    Chain_Shutdown();
}

TEST(shutdown_ends_each_scene_once_and_removes_its_draw)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_DrawnMenu, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_DrawnPause, SCENE_MENU)));
    Chain_Shutdown();
    CHECK_EQ_STR(m_Log, "+M+U-U-M");
    CHECK(Chain_RunCalc() == CHAIN_RUN_QUIT);
    Chain_RunDraw();
    CHECK_EQ_STR(m_Log, "+M+U-U-M");
}
