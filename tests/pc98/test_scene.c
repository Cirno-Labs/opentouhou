#include "tests/test.h"

#include "core/base/utils.h"
#include "pc98/scene.h"

#include <string.h>

// SCENE_AGAIN requests SCENE_PLAY as it begins; no transition reaches
// SCENE_LOST.
enum SCENE : int32_t {
    SCENE_MENU,
    SCENE_PLAY,
    SCENE_AGAIN,
    SCENE_PAUSE,
    SCENE_LOST,
    SCENE_COUNT,
};

// Logs "iX" for an init, "+X" for a begin, "-X" for an end and "uX" for an
// update, X naming the scene.
static char m_Log[64];
static SCENE m_From;
static SCENE m_Next;
static SCENE m_UpdateRequest;
static SCENE m_FailingInit = SCENE_NONE;
static SCENE m_PopOnUpdate = SCENE_NONE;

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
    }                                                                          \
    static void M_Update##name_(void)                                          \
    {                                                                          \
        M_Log('u', letter_);                                                   \
        if (m_PopOnUpdate == scene_) {                                         \
            Scene_Pop();                                                       \
        }                                                                      \
    }                                                                          \
    static void M_End##name_(const SCENE next)                                 \
    {                                                                          \
        M_Log('-', letter_);                                                   \
        m_Next = next;                                                         \
    }                                                                          \
    static const SCENE_STRATEGY m_##name_ = {                                  \
        .init = M_Init##name_,                                                 \
        .begin = M_Begin##name_,                                               \
        .update = M_Update##name_,                                             \
        .end = M_End##name_,                                                   \
    };

M_SCENE(Menu, 'M', SCENE_MENU)
M_SCENE(Pause, 'U', SCENE_PAUSE)

static RESULT M_BeginPlay(const SCENE from)
{
    M_Log('+', 'P');
    m_From = from;
    return OK;
}

static void M_UpdatePlay(void)
{
    M_Log('u', 'P');
    if (m_UpdateRequest != SCENE_NONE) {
        Scene_Request(m_UpdateRequest);
    }
}

static void M_EndPlay(const SCENE next)
{
    M_Log('-', 'P');
    m_Next = next;
}

static const SCENE_STRATEGY m_Play = {
    .begin = M_BeginPlay,
    .update = M_UpdatePlay,
    .end = M_EndPlay,
};

static RESULT M_BeginAgain(const SCENE from)
{
    M_Log('+', 'A');
    Scene_Request(SCENE_PLAY);
    return OK;
}

static const SCENE_STRATEGY m_Again = { .begin = M_BeginAgain };

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_MENU] = &m_Menu,
    [SCENE_PLAY] = &m_Play,
    [SCENE_AGAIN] = &m_Again,
    [SCENE_PAUSE] = &m_Pause,
};

static const SCENE_TRANSITION m_Transitions[] = {
    { SCENE_MENU, SCENE_PLAY, SCENE_SWITCH },
    { SCENE_MENU, SCENE_NONE, SCENE_SWITCH },
    { SCENE_PLAY, SCENE_MENU, SCENE_SWITCH },
    { SCENE_PLAY, SCENE_AGAIN, SCENE_SWITCH },
    { SCENE_PLAY, SCENE_PAUSE, SCENE_PUSH },
    { SCENE_AGAIN, SCENE_PLAY, SCENE_SWITCH },
};

static const SCENE_FLOW m_Flow = {
    .scenes = m_Scenes,
    .scene_count = SCENE_COUNT,
    .transitions = m_Transitions,
    .transition_count = ARRAY_SIZE(m_Transitions),
    .first = SCENE_MENU,
};

static const SCENE_FLOW m_TopOnlyFlow = {
    .scenes = m_Scenes,
    .scene_count = SCENE_COUNT,
    .transitions = m_Transitions,
    .transition_count = ARRAY_SIZE(m_Transitions),
    .first = SCENE_MENU,
    .top_only = true,
};

// Begins SCENE_MENU of flow and clears the log.
static void M_SetupFlow(const SCENE_FLOW *const flow)
{
    m_UpdateRequest = SCENE_NONE;
    m_PopOnUpdate = SCENE_NONE;
    CHECK(IS_OK(Scene_Init(flow)));
    m_Log[0] = '\0';
}

// Begins SCENE_MENU and clears the log.
static void M_Setup(void)
{
    M_SetupFlow(&m_Flow);
}

// Switches to SCENE_PLAY of flow and clears the log.
static void M_PlayFlow(const SCENE_FLOW *const flow)
{
    M_SetupFlow(flow);
    Scene_Request(SCENE_PLAY);
    CHECK(Scene_Update());
    m_Log[0] = '\0';
}

// Switches to SCENE_PLAY and clears the log.
static void M_Play(void)
{
    M_PlayFlow(&m_Flow);
}

TEST(init_runs_the_inits_in_order_then_begins_the_first_scene)
{
    m_Log[0] = '\0';
    CHECK(IS_OK(Scene_Init(&m_Flow)));
    CHECK_EQ_STR(m_Log, "iMiU+M");
    CHECK_EQ_INT(m_From, SCENE_NONE);
    CHECK_EQ_INT(Scene_Get(), SCENE_MENU);
}

TEST(a_failing_init_stops_before_the_first_scene_begins)
{
    m_Log[0] = '\0';
    m_FailingInit = SCENE_PAUSE;
    const bool ok = IS_OK(Scene_Init(&m_Flow));
    m_FailingInit = SCENE_NONE;
    CHECK(!ok);
    CHECK_EQ_STR(m_Log, "iMiU");
}

TEST(the_bottom_switches_after_the_ticks_updates)
{
    M_Play();
    m_UpdateRequest = SCENE_MENU;
    Scene_Push(SCENE_PAUSE);
    CHECK_EQ_INT(Scene_GetTop(), SCENE_PAUSE);
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "+UuUuP-U-P+M");
    CHECK_EQ_INT(Scene_GetTop(), SCENE_MENU);
    CHECK_EQ_INT(m_Next, SCENE_MENU);
    CHECK_EQ_INT(m_From, SCENE_PLAY);
    CHECK_EQ_INT(Scene_Get(), SCENE_MENU);
}

TEST(a_request_made_as_a_scene_begins_switches_in_the_same_tick)
{
    M_Play();
    Scene_Request(SCENE_AGAIN);
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "uP-P+A+P");
    CHECK_EQ_INT(m_From, SCENE_AGAIN);
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
}

TEST(a_request_with_no_transition_is_ignored)
{
    M_Play();
    Scene_Request(SCENE_LOST);
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "uP");
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
    Scene_Request(SCENE_PAUSE);
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "uPuP");
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
}

TEST(a_push_begins_at_once_and_a_pop_ends_the_top)
{
    M_Play();
    Scene_Push(SCENE_PAUSE);
    CHECK_EQ_STR(m_Log, "+U");
    CHECK_EQ_INT(m_From, SCENE_PLAY);
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "+UuUuP");
    Scene_Pop();
    CHECK_EQ_STR(m_Log, "+UuUuP-U");
    CHECK_EQ_INT(m_Next, SCENE_NONE);
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "+UuUuP-UuP");
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
}

TEST(a_push_happens_only_where_listed)
{
    M_Setup();
    Scene_Push(SCENE_PAUSE);
    Scene_Push(SCENE_PLAY);
    CHECK_EQ_STR(m_Log, "");
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "uM");
}

TEST(popping_the_last_scene_quits)
{
    M_Setup();
    Scene_Pop();
    CHECK_EQ_STR(m_Log, "-M");
    CHECK_EQ_INT(m_Next, SCENE_NONE);
    CHECK(!Scene_Update());
}

TEST(the_last_scene_pops_only_where_it_may_quit)
{
    M_Play();
    Scene_Pop();
    CHECK_EQ_STR(m_Log, "");
    CHECK(Scene_Update());
}

TEST(a_request_for_none_quits)
{
    M_Setup();
    Scene_Request(SCENE_NONE);
    CHECK(!Scene_Update());
}

TEST(a_top_only_flow_holds_the_scene_under_a_push)
{
    M_PlayFlow(&m_TopOnlyFlow);
    Scene_Push(SCENE_PAUSE);
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "+UuU");
    m_PopOnUpdate = SCENE_PAUSE;
    CHECK(Scene_Update());
    CHECK_EQ_STR(m_Log, "+UuUuU-UuP");
}
