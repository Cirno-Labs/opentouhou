#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/scene.h"
#include "th09/scenes/gameplay.h"
#include "th09/session.h"

// Starts a story game of Reimu on Normal from the title.
static void M_StartStory(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_Run(1);
    Session_SetMode(SESSION_MODE_STORY);
    Session_SetCharacter(SIDE_P1, CHARACTER_REIMU);
    Session_SetDifficulty(DIFFICULTY_NORMAL);
    Session_SetRound(0);
    const SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_GAME };
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
}

TEST(a_new_game_starts_the_story_lives_and_the_rank)
{
    M_StartStory("new_game");
    CHECK(g_Session->run.playing);
    CHECK_EQ_INT((int32_t)g_Session->sides[SIDE_P1].lives, 2);
    CHECK_EQ_INT(g_Session->rank.value, 1);
    CHECK_EQ_INT(g_Session->rank.interval, 1200);
    CHECK_EQ_INT(g_Session->story.opponent->round, 0);
    MenuSetup_Stop();
}

TEST(the_next_stage_keeps_the_game_and_draws_the_next_opponent)
{
    M_StartStory("next_stage");
    const int32_t first = g_Session->run.characters[SIDE_P2];
    Session_AddScore(SIDE_P2, 1000);
    Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Session->story.round, 1);
    CHECK(g_Session->story.met[first]);
    CHECK_EQ_INT(g_Session->story.opponent->round, 1);
    CHECK_EQ_INT(g_Session->sides[SIDE_P2].score.value, 0);
    CHECK_EQ_INT(g_Session->rank.value, 2);
    MenuSetup_Stop();
}

TEST(a_restart_loads_a_new_game)
{
    M_StartStory("restart");
    Session_AddScore(SIDE_P1, 1000);
    Scene_Notify(SCENE_EVENT_RESTART);
    MenuSetup_Run(1);
    CHECK_EQ_INT(g_Session->story.round, 0);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].score.value, 0);
    MenuSetup_Stop();
}

TEST(the_match_counts_its_frames_and_the_shown_score)
{
    M_StartStory("frames");
    // The match runs its first calc in the calc that it begins.
    CHECK_EQ_INT(g_Session->run.frames, 1);
    Session_AddScore(SIDE_P1, 1500);
    MenuSetup_Run(3);
    CHECK_EQ_INT(g_Session->run.frames, 4);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].score.shown, 30);
    Scene_Notify(SCENE_EVENT_DONE);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    CHECK(!g_Session->run.playing);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].score.shown, 150);
    MenuSetup_Stop();
}
