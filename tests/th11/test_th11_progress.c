#include "tests/test.h"
#include "th11/progress.h"

#include <string.h>

static const LAST_NAME m_Name = { "ABC     " };
static HIGH_SCORE_LIST m_Lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT];

TEST(ending_flags_distinguish_easy_seen_and_normal_unlock)
{
    Progress_Reset();
    CHECK(!Progress_MarkEnding(1, 2, 0, true));
    CHECK_EQ_INT(g_Progress->settings.cleared[1][2], 1);
    CHECK(Progress_HasSeenGoodEnding());
    CHECK(!Progress_HasAnyClear());
    CHECK(Progress_MarkEnding(1, 2, 1, true));
    CHECK_EQ_INT(g_Progress->settings.cleared[1][2], 0x11);
    CHECK(Progress_HasAnyClear());
    CHECK(Progress_MarkEnding(1, 2, 0, true));
    CHECK(!Progress_HasAnyClear());
    CHECK(!Progress_MarkEnding(0, 0, 3, false));
    CHECK_EQ_INT(g_Progress->settings.bad_endings[0][0], 0x11);
    CHECK(!Progress_HasAnyClear());
}

TEST(unlock_sequence_assigns_all_sixteen_raw_flag_bytes)
{
    Progress_Reset();
    Progress_OpenAllPractice();
    for (int32_t c = 0; c < SCORE_CHARACTER_COUNT; c++) {
        for (int32_t p = 0; p < SCORE_PARTNER_COUNT; p++) {
            CHECK_EQ_INT(g_Progress->settings.bad_endings[c][p], 0x11);
            CHECK_EQ_INT(g_Progress->settings.cleared[c][p], 0x11);
            const SCORE_RECORD *const record = Progress_GetRecord(c, p);
            for (int32_t d = 0; d < SCORE_DIFFICULTY_EXTRA; d++) {
                for (int32_t s = 0; s < PRACTICE_STAGE_COUNT; s++) {
                    CHECK(record->practice[d][s].open);
                    CHECK(!record->practice[d][s].cleared);
                }
            }
        }
    }
    CHECK_EQ_INT(g_Progress->settings.any_cleared, 0x11);
    CHECK_EQ_INT(g_Progress->settings.reserved_23[2], 0x11);
    CHECK(!g_Progress->records[SCORE_ALL_SHOTS].practice[0][0].open);
}

TEST(all_six_shots_keep_independent_counts_and_shared_spell_totals)
{
    Progress_Reset();
    for (int32_t c = 0; c < SCORE_CHARACTER_COUNT; c++) {
        for (int32_t p = 0; p < SCORE_PARTNER_COUNT; p++) {
            Progress_CountPlay(c, p);
            Progress_CountPlayFrame(c, p);
            Progress_CountClear(c, p, SCORE_DIFFICULTY_EXTRA);
            Progress_CountSpellAttempt(c, p, 174, "Last spell");
            Progress_CountSpellCapture(c, p, 174);
            const SCORE_RECORD *const record = Progress_GetRecord(c, p);
            CHECK_EQ_INT(record->play_count, 1);
            CHECK_EQ_INT(record->play_frames, 1);
            CHECK_EQ_INT(record->clears[4], 1);
            CHECK_EQ_INT(record->spell_cards[174].captures, 1);
        }
    }
    const SCORE_RECORD *const total = &g_Progress->records[SCORE_ALL_SHOTS];
    CHECK_EQ_INT(total->spell_cards[174].attempts, 6);
    CHECK_EQ_INT(total->spell_cards[174].captures, 6);
    CHECK_EQ_STR((const char *)total->spell_cards[174].name, "Last spell");
    CHECK_EQ_INT(total->play_count, 0);
}

TEST(practice_uses_one_based_stages_and_excludes_extra)
{
    Progress_Reset();
    Progress_MarkStageCleared(1, 2, 3, 6);
    Progress_KeepPracticeScore(1, 2, 3, 6, 700);
    Progress_KeepPracticeScore(1, 2, 3, 6, 200);
    Progress_MarkStageCleared(1, 2, 4, 7);
    Progress_KeepPracticeScore(1, 2, 4, 7, 900);
    Progress_MarkStageCleared(1, 2, -1, 1);
    Progress_MarkStageCleared(1, 2, 0, 0);
    Progress_MarkStageCleared(1, 2, 0, 7);
    const PRACTICE_SCORE *const practice =
        &Progress_GetRecord(1, 2)->practice[3][5];
    CHECK(practice->open && practice->cleared);
    CHECK_EQ_INT(practice->score, 700);
    CHECK(!Progress_GetRecord(1, 2)->practice[0][0].open);
}

TEST(high_score_lists_last_name_and_heard_tracks_keep_their_slots)
{
    Progress_Reset();
    memset(m_Lists, 0, sizeof(m_Lists));
    m_Lists[4][6].entries[9].date = INT64_C(0x123456789);
    m_Lists[3][5].entries[0].score = 500;
    Progress_SaveHighScoreLists(m_Lists, &m_Name);
    CHECK_EQ_INT(
        g_Progress->records[6].high_scores[4][9].date, INT64_C(0x123456789));
    CHECK_EQ_INT(Progress_GetRecord(1, 2)->high_scores[3][0].score, 500);
    CHECK(
        memcmp(g_Progress->settings.last_name, m_Name.name, sizeof(m_Name.name))
        == 0);
    Progress_MarkBgmHeard(-1);
    Progress_MarkBgmHeard(32);
    Progress_MarkBgmHeard(31);
    CHECK(g_Progress->settings.bgm_heard[31]);
    CHECK(!g_Progress->settings.bgm_heard[0]);
}
