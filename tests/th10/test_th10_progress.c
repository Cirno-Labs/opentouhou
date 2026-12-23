#include "tests/test.h"
#include "th10/progress.h"
#include "th10/saves.h"
#include "th10/session.h"

#include <string.h>

static const LAST_NAME m_Name = { "ABC     " };

// Starts Reimu B on Hard with every list empty and score points.
static void M_StartRun(const int32_t points)
{
    Progress_Reset();
    Session_Reset();
    Session_SetShotType(1);
    Session_SetDifficulty(DIFFICULTY_HARD);
    Session_StartGame(0, 0);
    Session_AddScore(points);
}

TEST(marking_an_ending_returns_whether_it_was_seen_before)
{
    Progress_Reset();
    CHECK(!Progress_MarkEnding(1, 2, false));
    CHECK(g_Progress->settings.bad_endings[1][2]);
    CHECK(!g_Progress->settings.cleared[1][2]);
    CHECK(!Progress_HasSeenGoodEnding());
    CHECK(Progress_MarkEnding(1, 2, false));
}

TEST(a_good_ending_clears_the_shot)
{
    Progress_Reset();
    CHECK(!Progress_MarkEnding(0, 1, true));
    CHECK(g_Progress->settings.cleared[0][1]);
    CHECK(!g_Progress->settings.bad_endings[0][1]);
    CHECK(Progress_HasSeenGoodEnding());
    CHECK(Progress_HasAnyClear());
    CHECK(!Progress_MarkEnding(1, 0, true));
}

TEST(saving_the_lists_writes_every_list_and_the_last_name)
{
    M_StartRun(0);
    static HIGH_SCORE_LIST lists[DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT];
    lists[DIFFICULTY_HARD][1].entries[0].score = 500;
    lists[DIFFICULTY_EXTRA][SCORE_SHOT_COUNT].entries[9].score = 300;
    Progress_SaveHighScoreLists(lists, &m_Name);
    const SCORE_RECORD *const reimu_b = Progress_GetRecord(CHARACTER_REIMU, 1);
    CHECK_EQ_INT(reimu_b->high_scores[DIFFICULTY_HARD][0].score, 500);
    const SCORE_RECORD *const all = &g_Progress->records[SCORE_SHOT_COUNT];
    CHECK_EQ_INT(all->high_scores[DIFFICULTY_EXTRA][9].score, 300);
    CHECK(
        memcmp(g_Progress->settings.last_name, m_Name.name, sizeof(m_Name.name))
        == 0);
}

TEST(a_practice_keeps_only_a_higher_score)
{
    M_StartRun(700);
    Session_SetStage(STAGE_2);
    Progress_KeepPracticeScore();
    Session_StartGame(0, 0);
    Session_AddScore(200);
    Progress_KeepPracticeScore();
    const SCORE_RECORD *const record = Progress_GetRecord(CHARACTER_REIMU, 1);
    CHECK_EQ_INT(record->practice[DIFFICULTY_HARD][1].score, 700);
}
