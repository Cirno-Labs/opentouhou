#include "tests/test.h"
#include "th095/game_time.h"
#include "th095/session.h"
#include "th095/sound.h"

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

TEST(each_scene_names_its_music)
{
    Session_Reset();
    Session_SetScene(0, 0);
    CHECK_EQ_INT(g_Session->music, SESSION_MUSIC_WIND_TOUR);
    CHECK_EQ_STR(Session_GetMusicPath(), "bgm/th095_01.wav");
    Session_SetScene(4, 2);
    CHECK_EQ_STR(Session_GetMusicPath(), "bgm/th095_02.wav");
    Session_SetScene(10, 1);
    CHECK_EQ_STR(Session_GetMusicPath(), "bgm/th095_03.wav");
    Session_SetScene(7, 0);
    CHECK_EQ_STR(Session_GetMusicPath(), "bgm/th095_04.wav");
    Session_SetScene(9, 6);
    CHECK_EQ_STR(Session_GetMusicPath(), "bgm/th095_04.wav");
    Session_SetScene(9, 7);
    CHECK_EQ_INT(g_Session->music, SESSION_MUSIC_WIND_GOD_GIRL);
    CHECK_EQ_STR(Session_GetMusicPath(), "bgm/th09_08_2.wav");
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

TEST(the_countdown_runs_out_once)
{
    Session_Reset();
    GameTime_Resume();
    CHECK(!Session_CountDownTime());
    Session_SetTimeLimit(2);
    CHECK(!Session_CountDownTime());
    CHECK_EQ_INT(g_Session->time_left.current, 1);
    CHECK(Session_CountDownTime());
    CHECK(!Session_CountDownTime());
    CHECK_EQ_INT(g_Session->time_left.current, 0);
}

TEST(the_countdown_sounds_its_last_seconds)
{
    Session_Reset();
    GameTime_Resume();
    Sound_Reset();
    Session_SetTimeLimit(661);
    Session_CountDownTime();
    CHECK_EQ_INT(g_SoundEvents->queue[0], -1);
    Session_SetTimeLimit(600);
    Session_CountDownTime();
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_TIMEOUT);
    Sound_Reset();
    Session_SetTimeLimit(360);
    Session_CountDownTime();
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_TIMEOUT_2);
}

TEST(starting_a_scene_clears_the_score_and_its_multiplier)
{
    Session_Reset();
    Session_StartScene();
    CHECK_EQ_INT(g_Session->score, 0);
    CHECK(g_Session->score_multiplier == 1.0f);
    Session_SetTimeLimit(60);
    CHECK_EQ_INT(g_Session->time_limit, 60);
    Session_AddScore(120);
    Session_AddScore(30);
    Session_SetScoreMultiplier(1.5f);
    CHECK_EQ_INT(g_Session->score, 150);
    CHECK(g_Session->score_multiplier == 1.5f);
    Session_StartScene();
    CHECK_EQ_INT(g_Session->score, 0);
    CHECK(g_Session->score_multiplier == 1.0f);
    CHECK_EQ_INT(g_Session->time_left.current, 0);
    CHECK_EQ_INT(g_Session->time_limit, 0);
}
