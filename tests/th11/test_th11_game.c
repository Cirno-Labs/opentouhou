#include "tests/host_fake.h"
#include "tests/test.h"
#include "th11/chain.h"
#include "th11/game.h"
#include "th11/game_time.h"
#include "th11/session.h"

#include "core/base/hook.h"

static uint32_t m_SeenWord;
static char m_Log[8];
static int32_t m_LogLength;

static CHAIN_STATUS M_See(void *const arg)
{
    m_SeenWord = g_Buttons->word;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Log(void *const arg)
{
    m_Log[m_LogLength++] = *(const char *)arg;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Reset(void *const arg)
{
    return CHAIN_RESET;
}

TEST(the_shell_keeps_running_with_no_scene_registered)
{
    FakeHost_Reset();
    CHECK(Result_Ignore(Game_Init()));
    const BUTTONS_SAMPLE input = {};
    CHECK(Game_Tick(&input));
    CHECK(Game_Tick(&input));
    Game_Shutdown();
}

TEST(tick_reads_all_physical_bits_before_other_calcs)
{
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_See, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&elem, 1)));
    const BUTTONS_SAMPLE input = { .focus = true, .cycle_window_size = true };
    CHECK(Game_Tick(&input));
    CHECK_EQ_INT(m_SeenWord, 0x800008);
    Game_Shutdown();
}

TEST(calcs_run_before_draw_and_equal_priorities_add_ahead)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM first;
    CHAIN_ELEM second;
    CHAIN_ELEM draw;
    Chain_InitElem(&first, M_Log, "1");
    Chain_InitElem(&second, M_Log, "2");
    Chain_InitElem(&draw, M_Log, "d");
    CHECK(Result_Ignore(Chain_AddCalc(&first, 1)));
    CHECK(Result_Ignore(Chain_AddCalc(&second, 1)));
    CHECK(Result_Ignore(Chain_AddDraw(&draw, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK_EQ_INT(m_LogLength, 3);
    CHECK_EQ_INT(m_Log[0], '2');
    CHECK_EQ_INT(m_Log[1], '1');
    CHECK_EQ_INT(m_Log[2], 'd');
    Game_Shutdown();
}

TEST(quit_stops_before_drawing)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM draw;
    Chain_InitElem(&draw, M_Log, "d");
    CHECK(Result_Ignore(Chain_AddDraw(&draw, 1)));
    CHECK(!Game_Tick(&(BUTTONS_SAMPLE) { .quit = true }));
    CHECK_EQ_INT(m_LogLength, 0);
    Game_Shutdown();
}

TEST(reset_restarts_the_chain_and_clears_input_and_slowdown)
{
    CHECK(Result_Ignore(Game_Init()));
    Session_SetCharacter(CHARACTER_MARISA);
    Session_AddScore(1234);
    Session_SetReplay(true);
    GameTime_SlowDown(0.5f);
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) { .shoot = true }));
    CHECK(GameTime_GetSpeed() == 1.0f);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->run.character, CHARACTER_REIMU);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK(!g_Session->run.in_replay);
    CHECK_EQ_INT(g_Buttons->word, 0);
    CHECK_EQ_INT(g_Buttons->pressed, 0);
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    Game_Shutdown();
}

TEST(game_time_changes_only_when_requested)
{
    GameTime_Resume();
    CHECK(GameTime_GetSpeed() == 1.0f);
    GameTime_SlowDown(0.125f);
    CHECK(GameTime_GetSpeed() == 0.125f);
    GameTime_Resume();
    CHECK(GameTime_GetSpeed() == 1.0f);
}

static bool m_InCalc;
static int32_t m_LiveCalcs;
static int32_t m_CleanupCalcs;

static void M_CalcStart(void *const arg, void *const data)
{
    m_InCalc = true;
}

static void M_CalcStop(void *const arg, void *const data)
{
    m_InCalc = false;
}

static void M_CountCalc(void *const arg, void *const data)
{
    if (m_InCalc) {
        m_LiveCalcs++;
    } else {
        m_CleanupCalcs++;
    }
}

TEST(calc_scope_excludes_reset_and_shutdown_cleanup)
{
    m_InCalc = false;
    m_LiveCalcs = 0;
    m_CleanupCalcs = 0;
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_CALC_START, M_CalcStart, nullptr },
        { GAME_EVENT_CALC_END, M_CalcStop, nullptr },
        { CHAIN_EVENT_CALC_END, M_CountCalc, nullptr },
    };
    CHECK(Result_Ignore(Hook_SubscribeAll(hooks, 3)));
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK_EQ_INT(m_LiveCalcs, 1);
    CHECK_EQ_INT(m_CleanupCalcs, 1);
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK_EQ_INT(m_LiveCalcs, 2);
    Game_Shutdown();
    CHECK_EQ_INT(m_LiveCalcs, 2);
    CHECK_EQ_INT(m_CleanupCalcs, 2);
    CHECK(!m_InCalc);
    Hook_Clear();
}

static bool m_Restarted;

static CHAIN_STATUS M_RestartOnce(void *const arg)
{
    if (!m_Restarted) {
        m_Restarted = true;
        return CHAIN_RESTART;
    }
    return CHAIN_CONTINUE;
}

TEST(chain_restart_ends_each_live_calc_within_one_tick)
{
    m_InCalc = false;
    m_LiveCalcs = 0;
    m_CleanupCalcs = 0;
    m_Restarted = false;
    const HOOK_SUBSCRIPTION hooks[] = {
        { GAME_EVENT_CALC_START, M_CalcStart, nullptr },
        { GAME_EVENT_CALC_END, M_CalcStop, nullptr },
        { CHAIN_EVENT_CALC_END, M_CountCalc, nullptr },
    };
    CHECK(Result_Ignore(Hook_SubscribeAll(hooks, 3)));
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM restart;
    Chain_InitElem(&restart, M_RestartOnce, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&restart, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) {}));
    CHECK(m_Restarted);
    CHECK_EQ_INT(m_LiveCalcs, 2);
    CHECK_EQ_INT(m_CleanupCalcs, 0);
    CHECK(!m_InCalc);
    Game_Shutdown();
    CHECK_EQ_INT(m_LiveCalcs, 2);
    CHECK_EQ_INT(m_CleanupCalcs, 1);
    Hook_Clear();
}
