#include "tests/test.h"
#include "th10/session.h"

#include <string.h>

TEST(a_new_game_starts_with_two_lives_and_full_faith)
{
    Session_Reset();
    Session_StartGame(12345, 3);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->score.high, 12345);
    CHECK_EQ_INT(g_Session->score.high_continues, 3);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.power, 0);
    CHECK_EQ_INT(g_Session->player.continues, 0);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN);
    CHECK_EQ_INT(g_Session->faith.gauge.current, 0);
    CHECK_EQ_INT(g_Session->faith.gauge.previous, -1);
}

TEST(a_continue_keeps_the_continues_once_and_lowers_the_rank)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_AddScore(500);
    Session_Continue();
    Session_StartGame(0, 0);
    CHECK_EQ_INT(g_Session->player.continues, 1);
    CHECK_EQ_INT(g_Session->score.value, 0);
    CHECK_EQ_INT(g_Session->rank, -512);
    Session_StartGame(0, 0);
    CHECK_EQ_INT(g_Session->player.continues, 0);
    CHECK_EQ_INT(g_Session->rank, 0);
}

TEST(the_continues_stop_at_nine)
{
    Session_Reset();
    for (int32_t i = 0; i < 12; i++) {
        Session_Continue();
    }
    CHECK_EQ_INT(g_Session->player.continues, 9);
}

TEST(a_game_past_stage_1_starts_with_4_power)
{
    Session_Reset();
    Session_SetStage(STAGE_3);
    Session_StartGame(0, 0);
    CHECK_EQ_INT(g_Session->player.power, 80);
}

TEST(a_clear_moves_the_stage_on_up_to_6_and_keeps_extra)
{
    Session_Reset();
    Session_SetStage(STAGE_5);
    Session_AdvanceStage();
    CHECK_EQ_INT(g_Session->run.stage, STAGE_6);
    Session_AdvanceStage();
    CHECK_EQ_INT(g_Session->run.stage, STAGE_6);
    Session_SetStage(STAGE_EXTRA);
    Session_AdvanceStage();
    CHECK_EQ_INT(g_Session->run.stage, STAGE_EXTRA);
}

TEST(a_practice_starts_with_nine_lives)
{
    Session_Reset();
    Session_SetPractice(true);
    Session_StartGame(0, 0);
    CHECK_EQ_INT(g_Session->player.lives, 9);
}

TEST(a_full_faith_does_not_drain)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_StartStage();
    Session_DecayFaith(1.0f);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN);
    CHECK_EQ_INT(g_Session->faith.decay, 9);
}

TEST(faith_drains_once_the_gauge_ran_out)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_StartStage();
    Session_SetFaith(60000);
    CHECK_EQ_INT(g_Session->faith.value, 6000);
    Session_DecayFaith(1.0f);
    CHECK_EQ_INT(g_Session->faith.value, 5991);
    CHECK_EQ_INT(g_Session->faith.decay, 18);
    Session_DecayFaith(1.0f);
    CHECK_EQ_INT(g_Session->faith.value, 5973);
}

TEST(faith_drains_no_lower_than_its_floor)
{
    Session_Reset();
    Session_StartStage();
    Session_SetFaith(50050);
    Session_DecayFaith(1.0f);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN);
}

TEST(each_stage_has_its_files)
{
    Session_Reset();
    CHECK(strcmp(Session_GetRoute()->background_path, "stage01.std") == 0);
    CHECK_EQ_INT(Session_GetRoute()->bgm[0], 1);
    Session_SetStage(STAGE_EXTRA);
    CHECK(strcmp(Session_GetRoute()->ecl_path, "stage07.ecl") == 0);
    CHECK(strcmp(Session_GetRoute()->music_paths[1], "bgm/th10_16.wav") == 0);
}

TEST(a_higher_score_becomes_the_high_score)
{
    Session_Reset();
    Session_StartGame(100, 0);
    Session_KeepHighScore();
    CHECK_EQ_INT(g_Session->score.high, 100);
}

TEST(a_raised_high_score_takes_the_runs_continues)
{
    Session_Reset();
    Session_StartGame(100, 3);
    Session_RaiseHighScore(250);
    CHECK_EQ_INT(g_Session->score.high, 250);
    CHECK_EQ_INT(g_Session->score.high_continues, 0);
}

TEST(an_extend_adds_a_life_up_to_nine_and_counts_itself)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_Extend();
    CHECK_EQ_INT(g_Session->player.lives, 3);
    CHECK_EQ_INT(g_Session->player.extends, 1);
    for (int32_t i = 0; i < SESSION_LIVES_MAX; i++) {
        Session_Extend();
    }
    CHECK_EQ_INT(g_Session->player.lives, SESSION_LIVES_MAX);
    CHECK_EQ_INT(g_Session->player.extends, 1 + SESSION_LIVES_MAX);
}

TEST(a_death_takes_a_life_and_a_third_of_the_faith_above_the_floor)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_SetFaith(80000);
    Session_LoseLife();
    CHECK_EQ_INT(g_Session->player.lives, 1);
    CHECK_EQ_INT(g_Session->faith.value, 7000);
    Session_LoseLife();
    CHECK_EQ_INT(g_Session->faith.value, 6334);
}

TEST(a_bomb_takes_a_tenth_of_its_points_from_faith_down_to_the_floor)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_SetFaith(80000);
    Session_LoseFaith(3000);
    CHECK_EQ_INT(g_Session->faith.value, 7700);
    Session_SetFaith(52000);
    Session_LoseFaith(3000);
    CHECK_EQ_INT(g_Session->faith.value, 5000);
}

TEST(the_rank_and_the_score_stop_at_their_limits)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_AddRank(2000);
    CHECK_EQ_INT(g_Session->rank, 1024);
    Session_AddRank(-4000);
    CHECK_EQ_INT(g_Session->rank, -1024);
    Session_AddPoints(1019);
    CHECK_EQ_INT(g_Session->score.value, 101);
    Session_AddScore(999999990);
    Session_AddScore(20);
    CHECK_EQ_INT(g_Session->score.value, 999999999);
    Session_SetPower(64);
    CHECK_EQ_INT(g_Session->player.power, 64);
}

TEST(power_stops_at_full_and_reports_each_new_level)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_SetPower(18);
    CHECK(!Session_AddPower(1));
    CHECK(Session_AddPower(1));
    CHECK_EQ_INT(g_Session->player.power, 20);
    Session_SetPower(95);
    CHECK(Session_AddPower(20));
    CHECK_EQ_INT(g_Session->player.power, SESSION_POWER_MAX);
    CHECK(!Session_AddPower(1));
    CHECK_EQ_INT(g_Session->player.power, SESSION_POWER_MAX);
}

TEST(faith_gains_a_tenth_of_its_points_and_holds_up_to_130_calcs)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_AddFaith(10000);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN + 1000);
    Session_AddFaith(10000000);
    CHECK_EQ_INT(g_Session->faith.value, 99999);
    Session_HoldFaith(100, 1.0f);
    CHECK_EQ_INT(g_Session->faith.gauge.current, 100);
    Session_HoldFaith(100, 1.0f);
    CHECK_EQ_INT(g_Session->faith.gauge.current, 130);
}

TEST(a_faith_cut_stops_at_the_floor)
{
    Session_Reset();
    Session_StartGame(0, 0);
    Session_AddFaith(40000);
    Session_CutFaith(3000);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN + 1000);
    Session_CutFaith(3000);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN);
}

TEST(lives_stop_at_9)
{
    Session_Reset();
    Session_StartGame(0, 0);
    CHECK(Session_AddLives(1));
    CHECK_EQ_INT(g_Session->player.lives, 3);
    for (int32_t i = 0; i < 6; i++) {
        Session_AddLives(1);
    }
    CHECK_EQ_INT(g_Session->player.lives, 9);
    CHECK(!Session_AddLives(1));
    CHECK_EQ_INT(g_Session->player.lives, 9);
}
