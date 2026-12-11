#include "tests/host_fake.h"
#include "tests/test.h"
#include "th08/progress.h"
#include "th08/saves.h"
#include "th08/session.h"

#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/writer.h"

#include <string.h>

#define M_HOUR 3600000

// Saves a score file whose spell card index is card, or with no spell card
// for a null card, then empties the progress, loads the play statistics as
// the game starts and plays the Scarlet Team on Hard.
static void M_SetUp(const int32_t index, const SPELL_CARD_HISTORY *const card)
{
    static SPELL_CARD_HISTORY cards[SPELL_CARD_COUNT];
    static CLEARS clears[SCORE_SHOT_SLOT_COUNT];
    static PRACTICE_SCORES practice[SCORE_SHOT_COUNT];
    static HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
    static LAST_NAME last_name;
    static const LAST_WORDS last_words = { .open = { [2] = 0xcf } };
    static const PLAY_STATS play_stats = {
        .header = { .magic = 0x54534c50, .size = 0x228, .version = 2 },
    };
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, nullptr)));
    Saves_Load();
    const SCORE_FILE empty = {};
    Saves_LoadClears(&empty, clears);
    Saves_LoadPractice(&empty, practice);
    Saves_LoadLastName(&empty, &last_name);
    practice[SHOT_TYPE_SCARLET_TEAM].scores[STAGE_4B][2] = 777;
    practice[SHOT_TYPE_SCARLET_TEAM].practised = 1;
    memset(cards, 0, sizeof(cards));
    if (card != nullptr) {
        cards[index] = *card;
        cards[index].header.magic = SPELL_CARD_MAGIC;
    }
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        for (int32_t s = 0; s < SCORE_SHOT_COUNT; s++) {
            Saves_ResetHighScores(&lists[d][s], d);
        }
    }
    const SAVES_PROGRESS progress = {
        .spell_cards = cards,
        .clears = clears,
        .practice = practice,
        .last_name = &last_name,
        .last_words = &last_words,
        .play_stats = &play_stats,
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(&writer, &empty, lists, &progress, 0x21, 0x43);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Saves_PutScoreFile(data, size);
    Session_Reset();
    Session_SetCharacter(SHOT_TYPE_SCARLET_TEAM);
    Session_SetDifficulty(DIFFICULTY_HARD);
    Progress_Reset();
    Progress_LoadPlayStats();
}

static void M_TearDown(void)
{
    Saves_Free();
    NullHost_CloseFiles();
}

TEST(attempt_stores_the_text_and_counts_for_the_shot_and_every_shot)
{
    SPELL_CARD_HISTORY stored = {};
    memset(stored.name, 0xcc, sizeof(stored.name));
    M_SetUp(7, &stored);
    Progress_LoadGameProgress();
    const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[7];
    Progress_AddSpellCardAttempt(7, "AB", "C");
    CHECK_EQ_STR((const char *)card->name, "AB");
    CHECK_EQ_INT(card->name[3], 0xcc);
    CHECK_EQ_STR((const char *)card->comment, "C");
    CHECK_EQ_INT(card->attempts[2], 1);
    CHECK_EQ_INT(card->attempts[SCORE_ALL_SHOTS], 1);
    CHECK_EQ_INT(card->difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(card->checksum, (uint8_t)('A' + 'B' + 2));
    Progress_AddSpellCardAttempt(7, "AB", "C");
    CHECK_EQ_INT(card->attempts[2], 2);
    CHECK_EQ_INT(card->practice_attempts[2], 0);
    M_TearDown();
}

TEST(spell_card_practice_counts_apart_and_stores_the_notes)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard(40);
    const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[40];
    Progress_AddSpellCardAttempt(40, "S", "");
    Progress_AddSpellCardCapture(40, 900, "one", "two");
    CHECK_EQ_INT(card->attempts[SCORE_ALL_SHOTS], 0);
    CHECK_EQ_INT(card->captures[2], 0);
    CHECK_EQ_INT(card->practice_attempts[2], 1);
    CHECK_EQ_INT(card->practice_captures[SCORE_ALL_SHOTS], 1);
    CHECK_EQ_INT(card->practice_max_bonus[2], 900);
    CHECK_EQ_STR((const char *)card->note, "one");
    CHECK_EQ_STR((const char *)card->note2, "two");
    CHECK_EQ_INT(g_Progress->entry.spell_cards[40], 1);
    M_TearDown();
}

TEST(attempt_resets_the_counts_when_the_checksum_does_not_match)
{
    const SPELL_CARD_HISTORY stored = {
        .attempts = { [0] = 40 },
        .captures = { [6] = 20 },
        .practice_max_bonus = { [1] = 1000 },
    };
    M_SetUp(3, &stored);
    Progress_LoadGameProgress();
    const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[3];
    CHECK_EQ_INT(card->attempts[0], 40);
    Progress_AddSpellCardAttempt(3, "X", "");
    CHECK_EQ_INT(card->attempts[0], 0);
    CHECK_EQ_INT(card->captures[6], 0);
    CHECK_EQ_INT(card->practice_max_bonus[1], 0);
    CHECK_EQ_INT(card->attempts[SCORE_ALL_SHOTS], 1);
    M_TearDown();
}

TEST(counts_stop_at_9999)
{
    const SPELL_CARD_HISTORY stored = {
        .name = "A",
        .attempts = { [2] = 9999, [12] = 1 },
        .captures = { [12] = 9999 },
        .checksum = (uint8_t)('A' + 9999 + 1 + 9999),
    };
    M_SetUp(0, &stored);
    Progress_LoadGameProgress();
    const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[0];
    Progress_AddSpellCardAttempt(0, "A", "");
    Progress_AddSpellCardCapture(0, 10, "", "");
    CHECK_EQ_INT(card->attempts[2], 9999);
    CHECK_EQ_INT(card->attempts[12], 2);
    CHECK_EQ_INT(card->captures[12], 9999);
    CHECK_EQ_INT(card->captures[2], 1);
    M_TearDown();
}

TEST(capture_keeps_the_best_bonus_compared_unsigned)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[9];
    Progress_AddSpellCardCapture(9, 500, "", "");
    Progress_AddSpellCardCapture(9, 300, "", "");
    CHECK_EQ_INT(card->max_bonus[2], 500);
    CHECK_EQ_INT(card->max_bonus[SCORE_ALL_SHOTS], 500);
    Progress_AddSpellCardCapture(9, -1, "", "");
    CHECK_EQ_INT(card->max_bonus[2], 0xffffffff);
    CHECK_EQ_INT(card->captures[2], 3);
    CHECK_EQ_INT(g_Progress->entry.spell_cards[9], 3);
    CHECK_EQ_INT(card->note[0], 0);
    M_TearDown();
}

TEST(replays_count_no_spell_cards)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    Session_SetReplay(true);
    Progress_AddSpellCardAttempt(8, "X", "");
    Progress_AddSpellCardCapture(8, 1, "", "");
    CHECK_EQ_INT(g_Progress->spell_cards[8].attempts[2], 0);
    CHECK_EQ_INT(g_Progress->spell_cards[8].captures[2], 0);
    CHECK_EQ_INT(g_Progress->entry.spell_cards[8], 0);
    M_TearDown();
}

TEST(load_game_progress_empties_the_spell_cards_and_starts_the_entry)
{
    M_SetUp(0, nullptr);
    Progress_AddSpellCardCapture(5, 1, "", "");
    Progress_LoadGameProgress();
    const SPELL_CARD_HISTORY *const card = &g_Progress->spell_cards[5];
    CHECK_EQ_INT(card->captures[SCORE_ALL_SHOTS], 0);
    CHECK_EQ_INT(card->header.magic, SPELL_CARD_MAGIC);
    CHECK_EQ_INT(card->header.size, 0x22c);
    CHECK_EQ_INT(card->header.version, 3);
    CHECK_EQ_INT(card->index, 5);
    CHECK_EQ_INT(g_Progress->entry.shot, SHOT_TYPE_SCARLET_TEAM);
    CHECK_EQ_INT(g_Progress->entry.difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(g_Progress->entry.spell_cards[5], 0);
    M_TearDown();
}

TEST(a_practice_plays_against_its_practice_score)
{
    M_SetUp(0, nullptr);
    Session_SetPractice(true);
    Session_SetStage(STAGE_4B);
    Progress_LoadGameProgress();
    const PRACTICE_SCORES *const practice =
        &g_Progress->practice[SHOT_TYPE_SCARLET_TEAM];
    CHECK_EQ_INT(g_Session->score.high, 777);
    CHECK_EQ_INT(practice->play_count[STAGE_4B][2], 1);
    Progress_KeepPracticeScore(SHOT_TYPE_SCARLET_TEAM, STAGE_4B, 2, 500);
    CHECK_EQ_INT(practice->scores[STAGE_4B][2], 777);
    Progress_KeepPracticeScore(SHOT_TYPE_SCARLET_TEAM, STAGE_4B, 2, 900);
    CHECK_EQ_INT(practice->scores[STAGE_4B][2], 900);
    M_TearDown();
}

TEST(restore_puts_back_the_spell_cards_of_the_game_start)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    Progress_AddSpellCardAttempt(5, "X", "");
    Progress_AddSpellCardCapture(5, 1, "", "");
    Progress_RestoreSpellCards();
    CHECK_EQ_INT(g_Progress->spell_cards[5].attempts[12], 0);
    CHECK_EQ_INT(g_Progress->spell_cards[5].captures[12], 0);
    M_TearDown();
}

// Attempts the cards that open Last Word 0xd4: 208, 209 and 210.
static void M_AttemptLastWords(void)
{
    for (int32_t card = 208; card <= 210; card++) {
        Progress_AddSpellCardAttempt(card, "X", "");
    }
}

TEST(load_title_progress_reads_the_last_words)
{
    M_SetUp(0, nullptr);
    Progress_LoadTitleProgress();
    CHECK(Progress_IsLastWordOpen(0xcf));
    CHECK(!Progress_IsLastWordOpen(0xcd));
    CHECK_EQ_INT(g_Progress->clears[0].no_continues[0], 1);
    M_TearDown();
}

TEST(a_save_keeps_the_progress_and_reloads_on_the_title)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    Progress_AddSpellCardAttempt(30, "X", "");
    Progress_MarkCleared(SHOT_TYPE_MAGIC_TEAM, 1, STAGE_6B, false);
    M_AttemptLastWords();
    Progress_UnlockLastWords();
    Progress_Save();
    Progress_Reset();
    Progress_LoadTitleProgress();
    CHECK_EQ_INT(g_Progress->spell_cards[30].attempts[2], 1);
    CHECK(Progress_HasExtraOpen(SHOT_TYPE_MAGIC_TEAM));
    CHECK(Progress_IsLastWordOpen(0xd4));
    CHECK(Progress_IsSpellCardSeen(30));
    M_TearDown();
}

TEST(a_save_with_the_score_disabled_keeps_the_spell_cards_of_the_file)
{
    const SPELL_CARD_HISTORY stored = {};
    M_SetUp(30, &stored);
    Progress_LoadGameProgress();
    Session_SetScoreDisabled(true);
    Progress_AddSpellCardAttempt(30, "X", "");
    Progress_Save();
    CHECK_EQ_INT(g_Progress->spell_cards[30].attempts[2], 0);
    M_TearDown();
}

TEST(stage_clears_mark_the_stage_bit_for_the_shot_and_every_shot)
{
    Session_Reset();
    Session_SetCharacter(SHOT_TYPE_YOUMU);
    Session_SetDifficulty(DIFFICULTY_LUNATIC);
    Session_SetStage(STAGE_4A);
    Progress_Reset();
    Progress_MarkStageCleared();
    const CLEARS *const clears = g_Progress->clears;
    CHECK_EQ_INT(clears[SHOT_TYPE_YOUMU].no_continues[3], 1 << STAGE_4A);
    CHECK_EQ_INT(clears[SCORE_ALL_SHOTS].with_continues[3], 1 << STAGE_4A);
    Session_Continue(2.0f);
    Session_SetStage(STAGE_5);
    Progress_MarkStageCleared();
    CHECK_EQ_INT(clears[SHOT_TYPE_YOUMU].no_continues[3], 1 << STAGE_4A);
    CHECK_EQ_INT(clears[SHOT_TYPE_YOUMU].with_continues[3], 0x28);
    Session_SetReplay(true);
    Session_SetStage(STAGE_1);
    Progress_MarkStageCleared();
    CHECK_EQ_INT(clears[SHOT_TYPE_YOUMU].with_continues[3], 0x28);
}

TEST(an_extra_clear_marks_final_a_as_the_original_does)
{
    Session_Reset();
    Session_SetCharacter(SHOT_TYPE_REIMU);
    Session_SetDifficulty(DIFFICULTY_EXTRA);
    Progress_Reset();
    Progress_MarkExtraCleared();
    const CLEARS *const clears = g_Progress->clears;
    CHECK_EQ_INT(clears[SHOT_TYPE_REIMU].no_continues[4], CLEAR_FINAL_A);
    CHECK_EQ_INT(clears[SHOT_TYPE_REIMU].with_continues[4], 0);
    CHECK_EQ_INT(clears[SCORE_ALL_SHOTS].no_continues[4], 0);
    CHECK_EQ_INT(clears[SCORE_ALL_SHOTS].with_continues[4], CLEAR_FINAL_A);
    CHECK_EQ_INT(g_Progress->play_stats.counts[4].clears, 1);
    CHECK_EQ_INT(g_Progress->play_stats.counts[6].clears, 0);
}

TEST(mark_cleared_returns_whether_the_route_was_cleared_before)
{
    Progress_Reset();
    CHECK(!Progress_MarkCleared(1, 2, STAGE_6A, true));
    const CLEARS *const clear = &g_Progress->clears[1];
    CHECK_EQ_INT(clear->no_continues[2], 0);
    CHECK_EQ_INT(clear->with_continues[2], CLEAR_FINAL_A);
    CHECK(Progress_MarkCleared(1, 0, STAGE_6A, true));
    CHECK(!Progress_MarkCleared(1, 2, STAGE_6A, false));
    CHECK(!Progress_MarkCleared(1, 2, STAGE_6B, false));
    CHECK(Progress_MarkCleared(1, 3, STAGE_6B, false));
    CHECK_EQ_INT(clear->no_continues[2], CLEAR_FINAL_A | CLEAR_FINAL_B);
    const CLEARS *const all = &g_Progress->clears[SCORE_ALL_SHOTS];
    CHECK_EQ_INT(all->no_continues[3], CLEAR_FINAL_B);
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->counts[2].clears, 3);
    CHECK_EQ_INT(stats->counts[6].clears, 5);
    CHECK_EQ_INT(stats->bgm_heard[0x12], 1);
    CHECK_EQ_INT(stats->bgm_heard[0x13], 1);
}

TEST(extra_opens_for_a_team_by_final_b_without_continues)
{
    for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
        Progress_Reset();
        Progress_MarkCleared(3, difficulty, STAGE_6B, false);
        CHECK(Progress_HasExtraOpen(3));
        CHECK(!Progress_HasExtraOpen(2));
        CHECK(Progress_AnyShotHasExtraOpen());
        CHECK(!Progress_AllShotsHaveExtraOpen());
    }
    Progress_Reset();
    Progress_MarkCleared(3, 2, STAGE_6A, false);
    Progress_MarkCleared(3, 2, STAGE_6B, true);
    Progress_MarkCleared(3, DIFFICULTY_EXTRA, STAGE_6B, false);
    CHECK(!Progress_HasExtraOpen(3));
    CHECK(!Progress_AnyShotHasExtraOpen());
    CHECK(Progress_HasExtraOpen(SHOT_TYPE_REIMU));
    CHECK(Progress_HasExtraOpen(SHOT_TYPE_YUYUKO));
    for (int32_t team = 0; team < 4; team++) {
        Progress_MarkCleared(team, 0, STAGE_6B, false);
    }
    CHECK(Progress_AllShotsHaveExtraOpen());
}

TEST(final_a_counts_with_continues_on_a_main_difficulty)
{
    Progress_Reset();
    Progress_MarkCleared(0, DIFFICULTY_EXTRA, STAGE_EXTRA, false);
    Progress_MarkCleared(1, 1, STAGE_6B, false);
    CHECK(!Progress_HasClearedFinalA(0));
    CHECK(!Progress_AnyShotHasClearedFinalA());
    CHECK(Progress_HasClearedFinalA(SHOT_TYPE_ALICE));
    Progress_MarkCleared(2, 3, STAGE_6A, true);
    CHECK(Progress_HasClearedFinalA(2));
    CHECK(!Progress_HasExtraOpen(2));
    CHECK(Progress_AnyShotHasClearedFinalA());
}

TEST(ending_skip_is_taken_once)
{
    M_SetUp(0, nullptr);
    Progress_Reset();
    CHECK(!Progress_TakeEndingSkip(4));
    CHECK_EQ_INT(g_Progress->play_stats.bgm_heard[0x12], 0x12);
    M_TearDown();
}

TEST(spell_cards_are_seen_by_attempts_and_last_words_by_opening)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    CHECK(!Progress_IsSpellCardSeen(10));
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard(10);
    Progress_AddSpellCardAttempt(10, "X", "");
    CHECK(Progress_IsSpellCardSeen(10));
    Progress_AddSpellCardAttempt(0xd4, "X", "");
    CHECK(!Progress_IsSpellCardSeen(0xd4));
    M_AttemptLastWords();
    Progress_UnlockLastWords();
    CHECK(Progress_IsSpellCardSeen(0xd4));
    CHECK(Progress_IsLastWordOpen(0xd4));
    CHECK_EQ_INT(g_Progress->last_words.open[7], 0xd4);
    M_TearDown();
}

TEST(clear_all_stages_marks_every_bit_and_counts_an_attempt)
{
    Progress_Reset();
    Progress_ClearAllStages();
    CHECK_EQ_INT(g_Progress->clears[12].no_continues[4], 0xffff);
    CHECK_EQ_INT(g_Progress->clears[0].with_continues[0], 0xffff);
    CHECK_EQ_INT(g_Progress->spell_cards[0xdd].attempts[12], 1);
    CHECK_EQ_INT(g_Progress->spell_cards[0xdd].checksum, 0);
    CHECK(Progress_AllShotsHaveExtraOpen());
}

TEST(plays_count_by_shot_and_stop_at_999999)
{
    Session_Reset();
    Session_SetCharacter(SHOT_TYPE_REMILIA);
    Session_SetDifficulty(1);
    Session_SetRetried(true);
    Progress_Reset();
    for (int32_t i = 0; i < 999999; i++) {
        Progress_CountPlay();
    }
    Progress_CountContinue();
    const PLAY_COUNTS *const counts = g_Progress->play_stats.counts;
    CHECK_EQ_INT(counts[1].plays[0], 999999);
    CHECK_EQ_INT(counts[6].plays[SHOT_TYPE_REMILIA + 1], 999999);
    CHECK_EQ_INT(counts[1].continues, 1);
    CHECK_EQ_INT(counts[6].continues, 1);
    CHECK_EQ_INT(counts[1].retries, 999999);
    CHECK_EQ_INT(counts[1].practices, 0);
}

TEST(replays_spell_practice_and_a_disabled_score_count_no_plays)
{
    Session_Reset();
    Progress_Reset();
    Session_SetReplay(true);
    Progress_CountPlay();
    Session_SetReplay(false);
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard(4);
    Progress_CountPlay();
    Session_SetSpellCardPractice(false);
    Session_SetScoreDisabled(true);
    Progress_CountPlay();
    CHECK_EQ_INT(g_Progress->play_stats.counts[6].plays[0], 0);
    Session_SetScoreDisabled(false);
    Session_SetPractice(true);
    Progress_CountPlay();
    CHECK_EQ_INT(g_Progress->play_stats.counts[6].practices, 1);
}

TEST(sum_totals_adds_the_clears_and_continues_of_each_difficulty)
{
    Session_Reset();
    Progress_Reset();
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        Session_SetDifficulty(d);
        Progress_CountContinue();
        Progress_MarkCleared(0, d, STAGE_6A, true);
    }
    Progress_SumTotals();
    const PLAY_COUNTS *const counts = g_Progress->play_stats.counts;
    CHECK_EQ_INT(counts[6].continues, 5);
    CHECK_EQ_INT(counts[6].clears, 5);
    Progress_MarkBgmHeard(3);
    CHECK_EQ_INT(g_Progress->play_stats.bgm_heard[3], 1);
}

TEST(play_time_measures_from_the_start_after_the_clock_goes_back)
{
    FakeHost_Reset();
    Session_Reset();
    Progress_Reset();
    g_FakeHost.wall_clock = 5 * (uint64_t)M_HOUR;
    Progress_StartPlayTime();
    g_FakeHost.wall_clock = 2 * (uint64_t)M_HOUR + 61500;
    Progress_AddPlayTime();
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->play_hours, 2);
    CHECK_EQ_INT(stats->play_minutes, 1);
    CHECK_EQ_INT(stats->play_seconds, 1);
    CHECK_EQ_INT(stats->play_milliseconds, 500);
    Session_SetReplay(true);
    g_FakeHost.wall_clock += M_HOUR;
    Progress_StopPlayTime();
    CHECK_EQ_INT(stats->play_hours, 2);
}

TEST(run_time_adds_nothing_after_the_clock_goes_back)
{
    FakeHost_Reset();
    g_FakeHost.wall_clock = 3 * (uint64_t)M_HOUR;
    Progress_AddRunTime();
    Progress_Reset();
    g_FakeHost.wall_clock = 1;
    Progress_AddRunTime();
    const PLAY_STATS *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->run_hours, 0);
    CHECK_EQ_INT(stats->run_milliseconds, 0);
    g_FakeHost.wall_clock = 1 + 61 * 60000;
    Progress_AddRunTime();
    CHECK_EQ_INT(stats->run_hours, 1);
    CHECK_EQ_INT(stats->run_minutes, 1);
}

// Captures count cards from first on in spell card practice.
static void M_CaptureInPractice(const int32_t first, const int32_t count)
{
    Session_SetSpellCardPractice(true);
    Session_SetPracticeSpellCard((int16_t)first);
    for (int32_t card = first; card < first + count; card++) {
        Progress_AddSpellCardAttempt(card, "X", "");
        Progress_AddSpellCardCapture(card, 1, "", "");
    }
    Session_SetSpellCardPractice(false);
}

TEST(last_words_open_by_final_b_clears_and_practice_captures)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    Progress_MarkCleared(SHOT_TYPE_BARRIER_TEAM, 0, STAGE_6B, false);
    Progress_MarkCleared(SHOT_TYPE_MARISA, 3, STAGE_6B, true);
    Progress_UnlockLastWords();
    CHECK(!Progress_IsLastWordOpen(0xcd));
    Progress_MarkCleared(SHOT_TYPE_REIMU, DIFFICULTY_HARD, STAGE_6B, false);
    Progress_UnlockLastWords();
    CHECK(Progress_IsLastWordOpen(0xcd));
    CHECK(Progress_IsLastWordOpen(0xd7));
    CHECK(!Progress_IsLastWordOpen(0xce));
    M_CaptureInPractice(0, 49);
    Progress_UnlockLastWords();
    CHECK(!Progress_IsLastWordOpen(0xcf));
    M_CaptureInPractice(49, 1);
    Progress_UnlockLastWords();
    CHECK(Progress_IsLastWordOpen(0xcf));
    CHECK(!Progress_IsLastWordOpen(0xd2));
    M_CaptureInPractice(171, 9);
    Progress_UnlockLastWords();
    CHECK(Progress_IsLastWordOpen(0xd2));
    M_TearDown();
}

TEST(last_words_open_by_the_cards_met_and_the_lunatic_clear)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    for (int32_t card = 205; card < 220; card++) {
        Progress_AddSpellCardAttempt(card, "X", "");
    }
    Progress_UnlockLastWords();
    CHECK(Progress_IsLastWordOpen(0xd4));
    CHECK(Progress_IsLastWordOpen(0xd5));
    CHECK(!Progress_IsLastWordOpen(0xdd));
    Progress_AddSpellCardAttempt(220, "X", "");
    Progress_AddSpellCardAttempt(137, "X", "");
    Progress_AddSpellCardCapture(137, 1, "", "");
    CHECK(!Progress_IsLastWordOpen(0xdc));
    Progress_MarkCleared(SHOT_TYPE_GHOST_TEAM, 3, STAGE_6A, true);
    Progress_UnlockLastWords();
    CHECK(Progress_IsLastWordOpen(0xdd));
    CHECK(Progress_IsLastWordOpen(0xd1));
    CHECK(Progress_IsLastWordOpen(0xdc));
    CHECK(!Progress_IsLastWordOpen(0xd3));
    M_TearDown();
}

TEST(spell_cards_have_the_difficulty_of_their_list)
{
    CHECK_EQ_INT(Progress_GetSpellCardDifficulty(2), DIFFICULTY_EASY);
    CHECK_EQ_INT(Progress_GetSpellCardDifficulty(10), DIFFICULTY_NORMAL);
    CHECK_EQ_INT(Progress_GetSpellCardDifficulty(0), DIFFICULTY_HARD);
    CHECK_EQ_INT(Progress_GetSpellCardDifficulty(190), DIFFICULTY_LUNATIC);
    CHECK_EQ_INT(Progress_GetSpellCardDifficulty(204), DIFFICULTY_EXTRA);
    CHECK_EQ_INT(
        Progress_GetSpellCardDifficulty(205), PROGRESS_LAST_WORD_DIFFICULTY);
    CHECK(Progress_IsLastSpell(204));
    CHECK(!Progress_IsLastSpell(205));
}
