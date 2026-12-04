#include "tests/test.h"

#include "core/base/utils.h"
#include "stg/chain.h"
#include "stg/scene.h"

#include <string.h>

// SCENE_AGAIN is a one-shot; SCENE_RESET has no strategy; no transition reaches
// SCENE_LOST.
enum SCENE : int32_t {
    SCENE_MENU,
    SCENE_PLAY,
    SCENE_AGAIN,
    SCENE_PAUSE,
    SCENE_RESET,
    SCENE_LOST,
    SCENE_COUNT,
};

// Logs "iX" for each init, "+X" for each begin and "-X" for each end, X
// naming the scene.
static char m_Log[64];
static SCENE m_FailingInit = SCENE_NONE;
static SCENE m_From;
static SCENE m_Next;
static SCENE m_PlayRequest;
static int32_t m_Calcs;
static int32_t m_Switches;
static int32_t m_Discards;
static int32_t m_Updates;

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
    static void M_End##name_(const SCENE next)                                 \
    {                                                                          \
        M_Log('-', letter_);                                                   \
        m_Next = next;                                                         \
    }

M_SCENE(Menu, 'M', SCENE_MENU)
M_SCENE(Pause, 'U', SCENE_PAUSE)

static RESULT M_BeginPlay(const SCENE from)
{
    M_Log('+', 'P');
    m_From = from;
    if (m_PlayRequest != SCENE_NONE) {
        Scene_Request(m_PlayRequest);
    }
    return OK;
}

static void M_EndPlay(const SCENE next)
{
    M_Log('-', 'P');
    m_Next = next;
}

static RESULT M_BeginAgain(const SCENE from)
{
    M_Log('+', 'A');
    Scene_Request(SCENE_PLAY);
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    m_Updates++;
    return CHAIN_CONTINUE;
}

static const SCENE_STRATEGY m_Menu = {
    .init = M_InitMenu,
    .begin = M_BeginMenu,
    .update = M_Update,
    .end = M_EndMenu,
    .calc_priority = 1,
};

static const SCENE_STRATEGY m_Play = {
    .begin = M_BeginPlay,
    .update = M_Update,
    .end = M_EndPlay,
    .calc_priority = 1,
};

static const SCENE_STRATEGY m_Again = { .begin = M_BeginAgain };

static const SCENE_STRATEGY m_Pause = {
    .init = M_InitPause,
    .begin = M_BeginPause,
    .update = M_Update,
    .end = M_EndPause,
    .calc_priority = 2,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_MENU] = &m_Menu,
    [SCENE_PLAY] = &m_Play,
    [SCENE_AGAIN] = &m_Again,
    [SCENE_PAUSE] = &m_Pause,
};

static const SCENE_TRANSITION m_Transitions[] = {
    { SCENE_NONE, SCENE_MENU, SCENE_KEEP_REPLAY },
    { SCENE_MENU, SCENE_PLAY, SCENE_KEEP_REPLAY },
    { SCENE_MENU, SCENE_RESET, SCENE_KEEP_REPLAY },
    { SCENE_MENU, SCENE_NONE, SCENE_KEEP_REPLAY },
    { SCENE_PLAY, SCENE_AGAIN, SCENE_KEEP_REPLAY },
    { SCENE_PLAY, SCENE_MENU, SCENE_DISCARD_REPLAY },
    { SCENE_PLAY, SCENE_NONE, SCENE_DISCARD_REPLAY },
    { SCENE_PLAY, SCENE_PAUSE, SCENE_PUSH },
    { SCENE_PAUSE, SCENE_MENU, SCENE_PUSH },
    { SCENE_AGAIN, SCENE_PLAY, SCENE_KEEP_REPLAY },
};

static void M_BeginCalc(void)
{
    m_Calcs++;
}

static void M_EndSwitch(void)
{
    m_Switches++;
}

static void M_DiscardReplay(void)
{
    m_Discards++;
}

static SCENE_FLOW m_Game = {
    .scenes = m_Scenes,
    .scene_count = SCENE_COUNT,
    .transitions = m_Transitions,
    .transition_count = ARRAY_SIZE(m_Transitions),
    .first = SCENE_MENU,
    .begin_calc = M_BeginCalc,
    .end_switch = M_EndSwitch,
    .discard_replay = M_DiscardReplay,
};

// Registers the game and runs the first calc into SCENE_MENU.
static void M_Setup(const bool drops_begin_requests)
{
    m_Game.drops_begin_requests = drops_begin_requests;
    m_PlayRequest = SCENE_NONE;
    m_Calcs = m_Switches = m_Discards = m_Updates = 0;
    Chain_Init();
    CHECK(IS_OK(Scene_Register(&m_Game)));
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    m_Log[0] = '\0';
}

// Switches to SCENE_PLAY and clears the log.
static void M_Play(void)
{
    Scene_Request(SCENE_PLAY);
    Chain_RunCalc();
    m_Log[0] = '\0';
}

TEST(the_first_calc_enters_the_first_scene)
{
    Chain_Init();
    m_Log[0] = '\0';
    m_Calcs = m_Switches = m_Updates = 0;
    CHECK(IS_OK(Scene_Register(&m_Game)));
    CHECK_EQ_STR(m_Log, "iMiU");
    CHECK_EQ_INT(Scene_Get(), SCENE_NONE);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_CONTINUE);
    CHECK_EQ_STR(m_Log, "iMiU+M");
    CHECK_EQ_INT(m_From, SCENE_NONE);
    CHECK_EQ_INT(Scene_Get(), SCENE_MENU);
    CHECK_EQ_INT(m_Calcs, 1);
    CHECK_EQ_INT(m_Switches, 1);
    CHECK_EQ_INT(m_Updates, 1);
    Chain_Shutdown();
}

TEST(a_failing_init_stops_before_any_scene_begins)
{
    Chain_Init();
    m_Log[0] = '\0';
    m_FailingInit = SCENE_PAUSE;
    const bool ok = IS_OK(Scene_Register(&m_Game));
    m_FailingInit = SCENE_NONE;
    CHECK(!ok);
    CHECK_EQ_STR(m_Log, "iMiU");
    Chain_Shutdown();
}

TEST(a_request_switches_the_bottom_at_the_next_calc)
{
    M_Setup(false);
    Scene_Request(SCENE_PLAY);
    CHECK_EQ_INT(Scene_Get(), SCENE_MENU);
    CHECK_EQ_STR(m_Log, "");
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "-M+P");
    CHECK_EQ_INT(m_Next, SCENE_PLAY);
    CHECK_EQ_INT(m_From, SCENE_MENU);
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
    CHECK_EQ_INT(m_Switches, 2);
    Chain_RunCalc();
    CHECK_EQ_INT(m_Switches, 2);
    Chain_Shutdown();
}

TEST(a_request_with_no_transition_switches_nothing)
{
    M_Setup(false);
    Scene_Request(SCENE_LOST);
    const int32_t updates = m_Updates;
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "");
    CHECK_EQ_INT(m_Updates, updates + 1);
    Chain_Shutdown();
}

TEST(a_one_shot_passes_its_request_on_in_the_same_calc)
{
    M_Setup(false);
    M_Play();
    Scene_Request(SCENE_AGAIN);
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "-P+A+P");
    CHECK_EQ_INT(m_From, SCENE_PLAY);
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
    Chain_Shutdown();
}

TEST(a_chain_takes_three_switches_in_one_calc)
{
    M_Setup(false);
    M_Play();
    m_PlayRequest = SCENE_MENU;
    Scene_Request(SCENE_AGAIN);
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "-P+A+P-P+M");
    CHECK_EQ_INT(Scene_Get(), SCENE_MENU);
    CHECK_EQ_INT(m_Discards, 1);
    Chain_Shutdown();
}

TEST(a_game_that_drops_begin_requests_stays)
{
    M_Setup(true);
    M_Play();
    m_PlayRequest = SCENE_MENU;
    Scene_Request(SCENE_AGAIN);
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "-P+A+P");
    m_Log[0] = '\0';
    Chain_RunCalc();
    CHECK_EQ_STR(m_Log, "");
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
    Chain_Shutdown();
}

TEST(a_push_begins_at_once_where_a_transition_allows_it)
{
    M_Setup(false);
    Scene_Push(SCENE_PAUSE);
    CHECK_EQ_STR(m_Log, "");
    M_Play();
    Scene_Push(SCENE_PAUSE);
    CHECK_EQ_STR(m_Log, "+U");
    CHECK_EQ_INT(m_From, SCENE_PLAY);
    Scene_Push(SCENE_PAUSE);
    CHECK_EQ_STR(m_Log, "+U");
    Scene_Pop();
    CHECK_EQ_STR(m_Log, "+U-U");
    CHECK_EQ_INT(m_Next, SCENE_NONE);
    CHECK_EQ_INT(Scene_Get(), SCENE_PLAY);
    Chain_Shutdown();
}

TEST(a_push_over_a_pushed_scene_pops_back_to_it)
{
    M_Setup(false);
    M_Play();
    Scene_Push(SCENE_PAUSE);
    Scene_Push(SCENE_MENU);
    CHECK_EQ_STR(m_Log, "+U+M");
    CHECK_EQ_INT(m_From, SCENE_PAUSE);
    Scene_Pop();
    CHECK_EQ_STR(m_Log, "+U+M-M");
    m_Updates = 0;
    Chain_RunCalc();
    CHECK_EQ_INT(m_Updates, 2);
    Chain_Shutdown();
}

TEST(a_discarding_transition_discards_the_replay)
{
    M_Setup(false);
    M_Play();
    CHECK_EQ_INT(m_Discards, 0);
    Scene_Request(SCENE_MENU);
    Chain_RunCalc();
    CHECK_EQ_INT(m_Discards, 1);
    Chain_Shutdown();
}

TEST(popping_the_last_scene_quits)
{
    M_Setup(false);
    Scene_Pop();
    CHECK_EQ_STR(m_Log, "-M");
    CHECK_EQ_INT(m_Next, SCENE_NONE);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    CHECK_EQ_INT(m_Discards, 0);
    Chain_Shutdown();
}

TEST(quitting_along_a_discarding_transition_discards_the_replay)
{
    M_Setup(false);
    M_Play();
    Scene_Pop();
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_QUIT);
    CHECK_EQ_INT(m_Discards, 1);
    Chain_Shutdown();
}

TEST(a_scene_with_no_strategy_resets_the_run)
{
    M_Setup(false);
    Scene_Request(SCENE_RESET);
    CHECK_EQ_INT(Chain_RunCalc(), CHAIN_RUN_RESET);
    CHECK_EQ_STR(m_Log, "");
    Chain_Shutdown();
}
