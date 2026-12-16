#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_play_setup.h"
#include "th08/scene.h"
#include "th08/session.h"

#include "stg/chain.h"

#define M_SHOOT 0x1
#define M_MENU 0x8
#define M_UP 0x10
#define M_DOWN 0x20
#define M_RETRY 0x4000
// Just after the original's game manager in the draw chain, as the stage.
#define M_STAGE_DRAW_PRIORITY 6

static int32_t m_StageDraws;

static CHAIN_STATUS M_CountStageDraw(void *const arg)
{
    m_StageDraws++;
    return CHAIN_CONTINUE;
}

// Starts a game and pauses it.
static void M_Pause(void)
{
    Th08Play_Run(1);
    Th08Play_Tick(M_MENU);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    Th08Play_Run(5);
}

TEST(resume_closes_the_menu_twenty_calcs_later)
{
    Th08Play_SetUp();
    M_Pause();
    Th08Play_Press(M_SHOOT);
    Th08Play_Run(18);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    Th08Play_Run(2);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(g_Session->run.playing);
    Th08Play_TearDown();
}

TEST(the_menu_button_closes_the_menu_too)
{
    Th08Play_SetUp();
    M_Pause();
    Th08Play_Press(M_MENU);
    Th08Play_Run(20);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    Th08Play_TearDown();
}

// The ticks run no draws, so the hold of the first pause is still in the
// chain when the second opens, as when the original's calc that resumes
// pauses again.
TEST(a_pause_opens_again_before_the_hold_of_the_last_is_drawn)
{
    Th08Play_SetUp();
    M_Pause();
    Th08Play_Press(M_SHOOT);
    Th08Play_Run(20);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    Th08Play_Tick(M_MENU);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    Th08Play_Run(5);
    Th08Play_Press(M_MENU);
    Th08Play_Run(20);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    Th08Play_TearDown();
}

TEST(quit_asks_first_and_yes_leaves_the_game)
{
    Th08Play_SetUp();
    M_Pause();
    Th08Play_Press(M_DOWN);
    Th08Play_Run(4);
    Th08Play_Press(M_SHOOT);
    Th08Play_Run(4);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    Th08Play_Press(M_UP);
    Th08Play_Run(4);
    Th08Play_Press(M_SHOOT);
    Th08Play_Run(22);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    Th08Play_TearDown();
}

TEST(retry_plays_a_practice_again_from_its_stage)
{
    Th08Play_SetUp();
    Session_SetPractice(true);
    Session_SetStage(STAGE_2);
    M_Pause();
    Th08Play_Press(M_RETRY);
    Th08Play_Run(20);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(g_Session->run.retried);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    CHECK_EQ_INT(fake_Gui.loading_bar_starts, 1);
    Th08Play_TearDown();
}

TEST(the_calc_that_retries_holds_the_stage_draws)
{
    Th08Play_SetUp();
    M_Pause();
    CHAIN_ELEM stage = { 0 };
    Chain_InitElem(&stage, M_CountStageDraw, nullptr);
    CHECK(IS_OK(Chain_AddDraw(&stage, M_STAGE_DRAW_PRIORITY)));
    Th08Play_Press(M_RETRY);
    int32_t held = 0;
    int32_t held_calc = -1;
    for (int32_t i = 0; i < 30; i++) {
        Th08Play_Tick(0);
        m_StageDraws = 0;
        Chain_RunDraw();
        if (m_StageDraws == 0) {
            held++;
            held_calc = i;
        }
    }
    CHECK_EQ_INT(held, 1);
    CHECK(held_calc >= 17);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    Chain_Remove(&stage);
    Th08Play_TearDown();
}
