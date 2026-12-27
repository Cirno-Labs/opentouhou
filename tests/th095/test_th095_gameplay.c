#include "tests/test.h"
#include "th095/game_time.h"
#include "th095/scenes/gameplay.h"

TEST(the_timer_counts_from_1_in_the_calc_that_begins_the_scene)
{
    GameTime_Resume();
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    CHECK_EQ_INT(g_Gameplay->timer.current, 0);
    CHECK(g_SceneGameplay.update() == CHAIN_CONTINUE);
    CHECK_EQ_INT(g_Gameplay->timer.current, 1);
    CHECK(g_SceneGameplay.update() == CHAIN_CONTINUE);
    CHECK_EQ_INT(g_Gameplay->timer.current, 2);
}

TEST(a_new_scene_starts_its_timer_again)
{
    GameTime_Resume();
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    g_SceneGameplay.update();
    CHECK(IS_OK(g_SceneGameplay.begin(SCENE_SELECT)));
    CHECK_EQ_INT(g_Gameplay->timer.current, 0);
}
