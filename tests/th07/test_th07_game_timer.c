#include "tests/shell_fake.h"
#include "tests/test.h"
#include "th07/game_timer.h"
#include "th07/progress.h"
#include "th07/session.h"

static void M_Setup(void)
{
    FakeShell_Reset();
    Session_Reset();
    Progress_Reset();
}

TEST(a_stopped_timer_measures_from_the_wall_clocks_start)
{
    M_Setup();
    GAME_TIMER timer = {};
    g_FakeShell.wall_clock = 2100;
    CHECK_EQ_INT(GameTimer_Measure(&timer), 2100);
    g_FakeShell.wall_clock = 2500;
    CHECK_EQ_INT(GameTimer_Measure(&timer), 400);
    GameTimer_Stop(&timer);
    CHECK_EQ_INT(GameTimer_Measure(&timer), 2500);
}

TEST(start_moves_the_timer_to_now)
{
    M_Setup();
    GAME_TIMER timer = {};
    g_FakeShell.wall_clock = 5000;
    GameTimer_Start(&timer);
    g_FakeShell.wall_clock = 6000;
    CHECK_EQ_INT(GameTimer_Measure(&timer), 1000);
}

TEST(a_wall_clock_going_backward_measures_from_its_start)
{
    M_Setup();
    GAME_TIMER timer = {};
    g_FakeShell.wall_clock = 5000;
    GameTimer_Start(&timer);
    g_FakeShell.wall_clock = 2000;
    CHECK_EQ_INT(GameTimer_Measure(&timer), 2000);
    g_FakeShell.wall_clock = 2500;
    CHECK_EQ_INT(GameTimer_Measure(&timer), 500);
}

TEST(add_play_time_carries_into_seconds_minutes_and_hours)
{
    M_Setup();
    g_FakeShell.wall_clock = 0;
    Progress_StartPlayTime();
    g_FakeShell.wall_clock = (uint64_t)3661 * 1000 + 500;
    Progress_AddPlayTime();
    const PLAY_STATS_RECORD *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->play_hours, 1);
    CHECK_EQ_INT(stats->play_minutes, 1);
    CHECK_EQ_INT(stats->play_seconds, 1);
    CHECK_EQ_INT(stats->play_milliseconds, 500);
}

TEST(start_play_time_moves_the_baseline_without_adding)
{
    M_Setup();
    g_FakeShell.wall_clock = 1000;
    Progress_AddPlayTime();
    g_FakeShell.wall_clock = 5000;
    Progress_StartPlayTime();
    const PLAY_STATS_RECORD *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->play_seconds, 1);
    g_FakeShell.wall_clock = 6000;
    Progress_AddPlayTime();
    CHECK_EQ_INT(stats->play_seconds, 2);
}

TEST(stop_play_time_adds_the_played_time_then_stops)
{
    M_Setup();
    g_FakeShell.wall_clock = 1000;
    Progress_StartPlayTime();
    g_FakeShell.wall_clock = 3000;
    Progress_StopPlayTime();
    const PLAY_STATS_RECORD *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->play_seconds, 2);
    // A stopped timer measures from the wall clock's start.
    g_FakeShell.wall_clock = 4000;
    Progress_AddPlayTime();
    CHECK_EQ_INT(stats->play_seconds, 6);
}

TEST(stop_play_time_in_a_replay_adds_no_time)
{
    M_Setup();
    Session_SetReplay(true);
    g_FakeShell.wall_clock = 1000;
    Progress_StartPlayTime();
    g_FakeShell.wall_clock = 3000;
    Progress_StopPlayTime();
    CHECK_EQ_INT(g_Progress->play_stats.play_seconds, 0);
}

TEST(add_run_time_carries_into_minutes_and_hours)
{
    M_Setup();
    g_FakeShell.wall_clock = 1000;
    Progress_AddRunTime();
    Progress_Reset();
    g_FakeShell.wall_clock += (uint64_t)3661 * 1000 + 500;
    Progress_AddRunTime();
    g_FakeShell.wall_clock += 600;
    Progress_AddRunTime();
    const PLAY_STATS_RECORD *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->run_hours, 1);
    CHECK_EQ_INT(stats->run_minutes, 1);
    CHECK_EQ_INT(stats->run_seconds, 2);
    CHECK_EQ_INT(stats->run_milliseconds, 100);
}
