#include "tests/host_fake.h"
#include "tests/test.h"
#include "th095/game.h"

#include "stg/chain.h"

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
