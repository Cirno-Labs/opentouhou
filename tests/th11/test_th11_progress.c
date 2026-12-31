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

TEST(insertion_precedes_ties_preserves_reserved_and_changes_only_selected_list)
{
    Progress_Reset();
    memset(m_Lists, 0, sizeof(m_Lists));
    for (int32_t row = 0; row < HIGH_SCORE_LIST_SIZE; row++) {
        HIGH_SCORE *const entry = &m_Lists[2][5].entries[row];
        entry->score = 100 - row * 10;
        entry->reserved = (uint8_t)(row + 80);
        entry->date = 1000 + row;
        memset(entry->name, 'a' + row, 8);
    }
    Progress_SaveHighScoreLists(m_Lists, &m_Name);
    const HIGH_SCORE candidate = {
        .score = 80,
        .stage = 8,
        .continues = 0xfe,
        .name = "        ",
        .reserved = 255,
        .date = INT64_C(0x123456789),
        .slowdown = -12.5f,
    };
    CHECK_EQ_INT(Progress_InsertHighScore(1, 2, 2, &candidate), 2);
    const SCORE_RECORD *const record = Progress_GetRecord(1, 2);
    const HIGH_SCORE *const list = record->high_scores[2];
    CHECK_EQ_INT(list[2].reserved, 82);
    CHECK_EQ_INT(list[2].stage, 8);
    CHECK_EQ_INT(list[2].continues, 254);
    CHECK_EQ_INT(list[2].date, candidate.date);
    CHECK(list[2].slowdown == -12.5f);
    CHECK(memcmp(&list[3], &m_Lists[2][5].entries[2], sizeof(*list)) == 0);
    CHECK(memcmp(&list[9], &m_Lists[2][5].entries[8], sizeof(*list)) == 0);
    CHECK_EQ_INT(Progress_GetRecord(1, 1)->high_scores[2][2].score, 0);
    CHECK_EQ_INT(
        g_Progress->records[SCORE_ALL_SHOTS].high_scores[2][2].score, 0);
    CHECK_EQ_INT(record->high_scores[1][0].score, 0);
    CHECK_EQ_INT(record->play_count, 0);
}

TEST(insertion_uses_signed_scores_and_rejects_below_tenth_without_mutation)
{
    Progress_Reset();
    memset(m_Lists, 0, sizeof(m_Lists));
    for (int32_t row = 0; row < HIGH_SCORE_LIST_SIZE; row++) {
        m_Lists[0][0].entries[row].score = -row;
    }
    Progress_SaveHighScoreLists(m_Lists, &m_Name);
    HIGH_SCORE candidate = { .score = INT32_MIN };
    CHECK_EQ_INT(Progress_InsertHighScore(0, 0, 0, &candidate), -1);
    CHECK(
        memcmp(
            Progress_GetRecord(0, 0)->high_scores[0], m_Lists[0][0].entries,
            sizeof(m_Lists[0][0].entries))
        == 0);
    candidate.score = -9;
    CHECK_EQ_INT(Progress_InsertHighScore(0, 0, 0, &candidate), 9);
    candidate.score = INT32_MAX;
    CHECK_EQ_INT(Progress_InsertHighScore(0, 0, 0, &candidate), 0);
    CHECK_EQ_INT(Progress_GetRecord(0, 0)->high_scores[0][1].score, 0);
}

TEST(high_score_name_setter_copies_nine_bytes_and_leaves_last_name_separate)
{
    Progress_Reset();
    const LAST_NAME raw = { .name = {
        'a',
        0x82,
        0xa0,
        'd',
        'e',
        'f',
        'g',
        'h',
        0x7f,
    }, };
    Progress_SetLastName(&m_Name);
    Progress_SetHighScoreName(1, 2, 4, 9, &raw);
    CHECK(
        memcmp(
            Progress_GetRecord(1, 2)->high_scores[4][9].name, raw.name,
            sizeof(raw.name))
        == 0);
    CHECK_EQ_STR((const char *)g_Progress->settings.last_name, "ABC     ");
    CHECK_EQ_INT(Progress_GetRecord(1, 2)->high_scores[4][8].name[0], 0);
    CHECK_EQ_INT(Progress_GetRecord(1, 1)->high_scores[4][9].name[0], 0);
}
