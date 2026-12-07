#include "tests/test.h"

#include "pc98/scene_strategy.h"

#include <string.h>

enum SCENE : int32_t {
    SCENE_MENU = 1,
    SCENE_PLAY,
    SCENE_PAUSE,
    SCENE_COUNT,
};

// Logs "iX" for each init, "+X" for each begin, "uX" for each update and
// "-X" for each end, X naming the scene.
static char m_Log[64];
static SCENE m_FailingInit;
static SCENE m_From;
static SCENE m_Next;
static bool m_PauseEnds;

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
        return OK;                                                             \
    }

M_SCENE(Menu, 'M', SCENE_MENU)
M_SCENE(Play, 'P', SCENE_PLAY)
M_SCENE(Pause, 'U', SCENE_PAUSE)

static void M_EndMenu(const SCENE next)
{
    M_Log('-', 'M');
    m_Next = next;
}

static void M_EndPause(const SCENE next)
{
    M_Log('-', 'U');
    m_Next = next;
}

static void M_UpdateMenu(void)
{
    M_Log('u', 'M');
}

static void M_UpdatePlay(void)
{
    M_Log('u', 'P');
}

static void M_UpdatePause(void)
{
    M_Log('u', 'U');
    if (m_PauseEnds) {
        SceneStrategy_End((SCENE)0);
    }
}

static const SCENE_STRATEGY m_Menu = {
    .init = M_InitMenu,
    .begin = M_BeginMenu,
    .update = M_UpdateMenu,
    .end = M_EndMenu,
};

static const SCENE_STRATEGY m_Play = {
    .init = M_InitPlay,
    .begin = M_BeginPlay,
    .update = M_UpdatePlay,
};

static const SCENE_STRATEGY m_Pause = {
    .init = M_InitPause,
    .begin = M_BeginPause,
    .update = M_UpdatePause,
    .end = M_EndPause,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_MENU] = &m_Menu,
    [SCENE_PLAY] = &m_Play,
    [SCENE_PAUSE] = &m_Pause,
};

static void M_Setup(void)
{
    m_FailingInit = (SCENE)0;
    m_PauseEnds = false;
    CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
    m_Log[0] = '\0';
}

TEST(init_runs_in_order_and_stops_at_a_failure)
{
    m_Log[0] = '\0';
    m_FailingInit = SCENE_PLAY;
    const bool ok = IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT));
    m_FailingInit = (SCENE)0;
    CHECK(!ok);
    CHECK_EQ_STR(m_Log, "iMiP");
}

TEST(a_scene_begins_and_ends_on_top_of_the_stack)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Menu, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, SCENE_MENU)));
    CHECK_EQ_INT(m_From, SCENE_MENU);
    SceneStrategy_End((SCENE)0);
    SceneStrategy_End(SCENE_PLAY);
    CHECK_EQ_STR(m_Log, "+M+U-U-M");
    CHECK_EQ_INT(m_Next, SCENE_PLAY);
}

TEST(end_all_closes_every_open_scene_top_first)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Menu, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_Play, SCENE_MENU)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, SCENE_PLAY)));
    SceneStrategy_EndAll();
    SceneStrategy_EndAll();
    CHECK_EQ_STR(m_Log, "+M+P+U-U-M");
    CHECK_EQ_INT(m_Next, 0);
}

TEST(a_scene_with_no_end_ends_quietly)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Play, SCENE_MENU)));
    SceneStrategy_End(SCENE_MENU);
    CHECK_EQ_STR(m_Log, "+P");
}

TEST(the_update_runs_top_first_and_reaches_the_scene_a_pop_uncovers)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Play, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, SCENE_PLAY)));
    SceneStrategy_Update(false);
    CHECK_EQ_STR(m_Log, "+P+UuUuP");
    m_Log[0] = '\0';
    m_PauseEnds = true;
    SceneStrategy_Update(false);
    CHECK_EQ_STR(m_Log, "uU-UuP");
}

TEST(top_only_holds_the_scene_under_a_push)
{
    M_Setup();
    CHECK(IS_OK(SceneStrategy_Begin(&m_Play, (SCENE)0)));
    CHECK(IS_OK(SceneStrategy_Begin(&m_Pause, SCENE_PLAY)));
    SceneStrategy_Update(true);
    CHECK_EQ_STR(m_Log, "+P+UuU");
    m_Log[0] = '\0';
    SceneStrategy_End((SCENE)0);
    SceneStrategy_Update(true);
    CHECK_EQ_STR(m_Log, "-UuP");
}
