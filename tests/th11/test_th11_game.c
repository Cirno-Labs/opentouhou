#include "tests/host_fake.h"
#include "tests/test.h"
#include "th11/chain.h"
#include "th11/game.h"
#include "th11/game_time.h"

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
    GameTime_SlowDown(0.5f);
    CHAIN_ELEM reset;
    Chain_InitElem(&reset, M_Reset, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&reset, 1)));
    CHECK(Game_Tick(&(BUTTONS_SAMPLE) { .shoot = true }));
    CHECK(GameTime_GetSpeed() == 1.0f);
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
