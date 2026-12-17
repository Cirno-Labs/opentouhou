#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_play_setup.h"
#include "th08/scene.h"
#include "th08/session.h"

#include "stg/chain.h"

#define M_SHOOT 0x1
#define M_SKIP 0x100
#define M_CONFIRM 0x1000
// Just after the original's game manager in the draw chain, as the stage.
#define M_STAGE_DRAW_PRIORITY 6

static int32_t m_StageDraws;

static CHAIN_STATUS M_CountStageDraw(void *const arg)
{
    m_StageDraws++;
    return CHAIN_CONTINUE;
}

// Plays the stage until the interface ends it.
static void M_EndStage(void)
{
    Th08Play_Run(1);
    fake_Gui.result.stage_ended = true;
    fake_Gui.calc(nullptr);
    fake_Gui.result.stage_ended = false;
    CHECK(Scene_IsOpen(SCENE_BONUS));
}

TEST(a_press_as_the_stage_ends_starts_the_next_at_once)
{
    Th08Play_SetUp();
    M_EndStage();
    Th08Play_Tick(M_SHOOT);
    Th08Play_Tick(0);
    CHECK(!Scene_IsOpen(SCENE_BONUS));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(fake_Gui.loading_bar_starts, 1);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    CHECK(g_Session->run.stage_cleared);
    Th08Play_TearDown();
}

TEST(a_press_as_the_next_stage_loads_starts_it_at_once)
{
    Th08Play_SetUp();
    M_EndStage();
    Th08Play_Run(1);
    CHECK(Scene_IsOpen(SCENE_BONUS));
    Th08Play_Tick(M_SHOOT);
    CHECK(!Scene_IsOpen(SCENE_BONUS));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    Th08Play_TearDown();
}

TEST(shoot_held_through_the_stage_end_starts_the_next_stage)
{
    Th08Play_SetUp();
    Th08Play_Tick(M_SHOOT);
    fake_Gui.result.stage_ended = true;
    fake_Gui.calc(nullptr);
    fake_Gui.result.stage_ended = false;
    Th08Play_Tick(M_SHOOT);
    CHECK(Scene_IsOpen(SCENE_BONUS));
    Th08Play_Tick(M_SHOOT);
    CHECK(!Scene_IsOpen(SCENE_BONUS));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    Th08Play_TearDown();
}

TEST(a_cleared_stage_waits_for_shoot_and_leaves_in_the_calc_after)
{
    Th08Play_SetUp();
    M_EndStage();
    Th08Play_Run(10);
    CHECK(Scene_IsOpen(SCENE_BONUS));
    Th08Play_Tick(M_SHOOT);
    CHECK(Scene_IsOpen(SCENE_BONUS));
    Th08Play_Tick(M_SHOOT);
    CHECK(!Scene_IsOpen(SCENE_BONUS));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    Th08Play_TearDown();
}

// The original's loader waits for a press of mask 0x1001, shoot or
// confirm: skip is 0x100 and does not count.
TEST(skip_does_not_start_the_next_stage_but_confirm_does)
{
    Th08Play_SetUp();
    Th08Play_Tick(M_SKIP);
    fake_Gui.result.stage_ended = true;
    fake_Gui.calc(nullptr);
    fake_Gui.result.stage_ended = false;
    Th08Play_Tick(M_SKIP);
    Th08Play_Tick(M_SKIP);
    Th08Play_Run(1);
    Th08Play_Tick(M_SKIP);
    Th08Play_Tick(M_SKIP);
    CHECK(Scene_IsOpen(SCENE_BONUS));
    Th08Play_Tick(M_CONFIRM);
    Th08Play_Tick(0);
    CHECK(!Scene_IsOpen(SCENE_BONUS));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    Th08Play_TearDown();
}

TEST(the_calc_that_ends_the_stage_holds_the_stage_draws)
{
    Th08Play_SetUp();
    CHAIN_ELEM stage = { 0 };
    Chain_InitElem(&stage, M_CountStageDraw, nullptr);
    CHECK(IS_OK(Chain_AddDraw(&stage, M_STAGE_DRAW_PRIORITY)));
    m_StageDraws = 0;
    M_EndStage();
    Chain_RunDraw();
    CHECK_EQ_INT(m_StageDraws, 1);
    Th08Play_Run(2);
    CHECK(Scene_IsOpen(SCENE_BONUS));
    Chain_RunDraw();
    CHECK_EQ_INT(m_StageDraws, 1);
    Th08Play_Press(M_SHOOT);
    CHECK(!Scene_IsOpen(SCENE_BONUS));
    Chain_RunDraw();
    CHECK_EQ_INT(m_StageDraws, 2);
    Chain_Remove(&stage);
    Th08Play_TearDown();
}

TEST(the_end_of_the_night_waits_for_shoot)
{
    Th08Play_SetUp();
    M_EndStage();
    Session_AddClock(12);
    const int32_t frames = g_Session->run.stage_frames;
    Th08Play_Run(10);
    CHECK(Scene_IsOpen(SCENE_BONUS));
    CHECK_EQ_INT(g_Session->run.stage_frames, frames);
    Th08Play_Press(M_SHOOT);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    Th08Play_TearDown();
}

TEST(stage_5_leads_to_6a_at_once)
{
    Th08Play_SetUp();
    Session_SetStage(STAGE_5);
    M_EndStage();
    Th08Play_Run(2);
    CHECK(!Scene_IsOpen(SCENE_BONUS));
    CHECK_EQ_INT(g_Session->run.stage, STAGE_6A);
    Th08Play_TearDown();
}

TEST(a_practice_waits_then_leaves_for_the_score_entry)
{
    Th08Play_SetUp();
    Session_SetPractice(true);
    M_EndStage();
    Th08Play_Run(5);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    Th08Play_Press(M_SHOOT);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    Th08Play_TearDown();
}

TEST(the_final_stage_ends_the_game_without_waiting)
{
    Th08Play_SetUp();
    Session_SetStage(STAGE_6A);
    M_EndStage();
    Th08Play_Run(3);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(g_Session->run.game_cleared);
    Th08Play_TearDown();
}
