#include "tests/test.h"
#include "th095/session.h"

TEST(set_scene_keeps_the_level_and_the_scene)
{
    Session_Reset();
    Session_SetScene(3, 5);
    CHECK_EQ_INT(g_Session->level, 3);
    CHECK_EQ_INT(g_Session->scene, 5);
    CHECK_EQ_INT(g_Session->world, 4);
    CHECK_EQ_INT(g_Session->enemy, 7);
}

TEST(the_scenes_of_a_level_alternate_its_enemies)
{
    Session_Reset();
    Session_SetScene(0, 1);
    CHECK_EQ_INT(g_Session->enemy, 2);
    Session_SetScene(0, 4);
    CHECK_EQ_INT(g_Session->enemy, 1);
    Session_SetScene(3, 7);
    CHECK_EQ_INT(g_Session->enemy, 8);
    Session_SetScene(11, 5);
    CHECK_EQ_INT(g_Session->enemy, 24);
}

TEST(the_extra_levels_take_their_world_by_scene)
{
    Session_Reset();
    Session_SetScene(10, 0);
    CHECK_EQ_INT(g_Session->world, 5);
    Session_SetScene(11, 3);
    CHECK_EQ_INT(g_Session->world, 6);
    Session_SetScene(10, 7);
    CHECK_EQ_INT(g_Session->world, 10);
}

TEST(reset_goes_back_to_the_first_scene)
{
    Session_Reset();
    Session_SetScene(9, 2);
    Session_Reset();
    CHECK_EQ_INT(g_Session->level, 0);
    CHECK_EQ_INT(g_Session->scene, 0);
    CHECK_EQ_INT(g_Session->world, 1);
    CHECK_EQ_INT(g_Session->enemy, 1);
}
