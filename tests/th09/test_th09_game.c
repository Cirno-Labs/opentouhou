#include "tests/host_fake.h"
#include "tests/test.h"
#include "th09/game.h"

#include "stg/chain.h"

static uint16_t m_SeenWords[SIDE_COUNT];

static CHAIN_STATUS M_See(void *const arg)
{
    for (SIDE_ID side = 0; side < SIDE_COUNT; side++) {
        m_SeenWords[side] = g_Buttons[side].word;
    }
    return CHAIN_CONTINUE;
}

TEST(tick_reads_every_input_before_the_other_calcs)
{
    CHECK(Result_Ignore(Game_Init()));
    CHAIN_ELEM elem;
    Chain_InitElem(&elem, M_See, nullptr);
    CHECK(Result_Ignore(Chain_AddCalc(&elem, 1)));
    const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT] = {
        { .shoot = true },
        { .bomb = true },
    };
    CHECK(Game_Tick(input));
    CHECK_EQ_INT(m_SeenWords[SIDE_P1], BUTTONS_MASK_shoot);
    CHECK_EQ_INT(m_SeenWords[SIDE_P2], BUTTONS_MASK_bomb);
    CHECK_EQ_INT(
        m_SeenWords[SIDE_SHARED], BUTTONS_MASK_shoot | BUTTONS_MASK_bomb);
    Game_Shutdown();
}
