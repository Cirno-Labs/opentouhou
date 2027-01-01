#include "tests/host_fake.h"
#include "tests/test.h"
#include "th10/game.h"

#include "stg/chain.h"

static uint16_t m_SeenWord;

static char m_Log[4];
static int32_t m_LogLength;

static CHAIN_STATUS M_Log(void *const arg)
{
    m_Log[m_LogLength++] = *(const char *)arg;
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_See(void *const arg)
{
    m_SeenWord = g_Buttons->word;
    return CHAIN_CONTINUE;
}

TEST(tick_reads_the_buttons_before_the_other_calcs)
{
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_See, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&elem, 1)));
    const BUTTONS_SAMPLE input = { .shoot = true, .left = true };
    Game_Tick(&input);
    CHECK_EQ_INT(m_SeenWord, BUTTONS_MASK_shoot | BUTTONS_MASK_left);
    Game_Shutdown();
}

TEST(an_element_runs_ahead_of_those_at_its_priority)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM first;
    CHAIN_ELEM second;
    Chain_InitElem(&first, M_Log, "1");
    Chain_InitElem(&second, M_Log, "2");
    CHECK(Result_Ignore(Chain_AddCalc(&first, 1)));
    CHECK(Result_Ignore(Chain_AddCalc(&second, 1)));
    const BUTTONS_SAMPLE input = {};
    Game_Tick(&input);
    CHECK_EQ_INT(m_LogLength, 2);
    CHECK_EQ_INT(m_Log[0], '2');
    CHECK_EQ_INT(m_Log[1], '1');
    Game_Shutdown();
}

TEST(the_first_tick_quits_without_the_loading_files)
{
    CHECK(Result_Ignore(Game_Init()));
    const BUTTONS_SAMPLE input = {};
    CHECK(!Game_Tick(&input));
    Game_Shutdown();
}
