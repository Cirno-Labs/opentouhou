#include "tests/test.h"
#include "tests/th08/fakes/fake.h"
#include "tests/th08/th08_play_setup.h"
#include "th08/scene.h"
#include "th08/session.h"

#define M_SHOOT 0x1

// Plays the stage until the interface ends it.
static void M_EndStage(void)
{
    Th08Play_Run(1);
    fake_Gui.result.stage_ended = true;
    fake_Gui.calc(nullptr);
    fake_Gui.result.stage_ended = false;
    CHECK(Scene_IsOpen(SCENE_BONUS));
}

TEST(a_cleared_stage_starts_the_next_at_once)
{
    Th08Play_SetUp();
    M_EndStage();
    Th08Play_Run(2);
    CHECK(!Scene_IsOpen(SCENE_BONUS));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(fake_Gui.loading_bar_starts, 1);
    CHECK_EQ_INT(g_Session->run.stage, STAGE_2);
    CHECK(g_Session->run.stage_cleared);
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
