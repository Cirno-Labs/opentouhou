#include "tests/host_fake.h"
#include "tests/test.h"
#include "th095/game.h"

#include "stg/chain.h"
#include "stg/random.h"

#include <stdint.h>

static uint16_t m_SeenWord;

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
    const BUTTONS_SAMPLE input = { .photo = true, .left = true };
    CHECK(Game_Tick(&input));
    CHECK_EQ_INT(m_SeenWord, BUTTONS_MASK_photo | BUTTONS_MASK_left);
    Game_Shutdown();
}

static char m_Log[4];
static int32_t m_LogLength;
static CHAIN_ELEM m_Added;
static CHAIN_ELEM m_Later;

static CHAIN_STATUS M_Log(void *const arg)
{
    m_Log[m_LogLength++] = *(const char *)arg;
    return CHAIN_CONTINUE;
}

static RESULT M_AddSibling(void *const arg)
{
    Chain_InitElem(&m_Added, M_Log, "s");
    return Chain_AddCalc(&m_Added, 1);
}

static CHAIN_STATUS M_LogAndAddLater(void *const arg)
{
    Chain_InitElem(&m_Later, M_Log, "l");
    CHECK(Result_Ignore(Chain_AddCalc(&m_Later, 2)));
    return M_Log(arg);
}

static void M_Tick(void)
{
    const BUTTONS_SAMPLE input = {};
    CHECK(Game_Tick(&input));
}

TEST(an_element_runs_after_those_at_its_priority)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM first;
    CHAIN_ELEM second;
    Chain_InitElem(&first, M_Log, "1");
    Chain_InitElem(&second, M_Log, "2");
    CHECK(Result_Ignore(Chain_AddCalc(&first, 1)));
    CHECK(Result_Ignore(Chain_AddCalc(&second, 1)));
    M_Tick();
    CHECK_EQ_INT(m_LogLength, 2);
    CHECK_EQ_INT(m_Log[0], '1');
    CHECK_EQ_INT(m_Log[1], '2');
    Game_Shutdown();
}

// An element that added links in at the same priority goes ahead of the
// element being added, which is linked in after added returns.
TEST(added_runs_before_the_element_is_linked_in)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_Log, "e");
    elem.added = M_AddSibling;
    CHECK(Result_Ignore(Chain_AddCalc(&elem, 1)));
    M_Tick();
    CHECK_EQ_INT(m_LogLength, 2);
    CHECK_EQ_INT(m_Log[0], 's');
    CHECK_EQ_INT(m_Log[1], 'e');
    Game_Shutdown();
}

// The run reads the next element after the callback, so an element added
// behind the running one runs in the same calc.
TEST(an_element_added_behind_the_running_one_runs_at_once)
{
    CHECK(Result_Ignore(Game_Init()));
    m_LogLength = 0;
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_LogAndAddLater, "e");
    CHECK(Result_Ignore(Chain_AddCalc(&elem, 1)));
    M_Tick();
    CHECK_EQ_INT(m_LogLength, 2);
    CHECK_EQ_INT(m_Log[0], 'e');
    CHECK_EQ_INT(m_Log[1], 'l');
    Game_Shutdown();
}

TEST(the_gameplay_rng_draws_th095s_sequence)
{
    Random_Seed(0x1234);
    CHECK_EQ_INT(Random_U16(), 0x7ac4);
    CHECK_EQ_INT(Random_U16(), 0x1e86);
    CHECK_EQ_INT(Random_U16(), 0x8d8c);
    CHECK_EQ_INT(Random_U16(), 0xd9a6);
    Random_Seed(0x1234);
    for (int32_t i = 0; i < 4; i++) {
        Random_U16();
    }
    CHECK(Random_F32() == 0x1.521ed0p-1f);
    CHECK_EQ_INT(g_Random->generated, 6);
    Random_Seed(0x1234);
    for (int32_t i = 0; i < 4; i++) {
        Random_U16();
    }
    CHECK_EQ_INT(Random_U32(), 0xa90f67b3);
}
