#include "tests/test.h"
#include "th07/progress.h"
#include "th07/saves.h"
#include "th07/session.h"

#include "core/base/memory.h"
#include "core/io/writer.h"
#include "shell/null.h"

#include <string.h>

// Saves a score file whose spell card index is card, or with no spell card
// for a null card, then empties the progress and plays shot 2 on Hard.
static void M_SetUp(const int32_t index, const SPELL_CARD_RECORD *const card)
{
    static SPELL_CARD_RECORD cards[SPELL_CARD_COUNT];
    static CLEAR_RECORD clears[SCORE_SHOT_COUNT];
    static PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                                   [SCORE_PRACTICE_DIFFICULTY_COUNT];
    static SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
    static const LAST_NAME_RECORD last_name = {
        .header = { .magic = 0x4d4e534c, .size = 0x18, .size2 = 0x18 },
    };
    static const PLAY_STATS_RECORD play_stats = {
        .header = { .magic = 0x54534c50, .size = 0x160, .version = 1 },
    };
    CHECK(Result_Ignore(NullShell_OpenFiles(nullptr, nullptr)));
    Saves_Load();
    const SCORE_FILE empty = {};
    Saves_LoadClears(&empty, clears);
    Saves_LoadPractice(&empty, practice);
    memset(cards, 0, sizeof(cards));
    if (card != nullptr) {
        cards[index] = *card;
        cards[index].header.magic = SPELL_CARD_MAGIC;
        cards[index].header.version = 1;
        cards[index].index = (uint16_t)index;
    }
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        for (int32_t s = 0; s < SCORE_SHOT_COUNT; s++) {
            Saves_InitScoreList(&lists[d][s], d);
        }
    }
    const SCORE_RECORDS records = {
        .spell_cards = cards,
        .clears = clears,
        .practice = practice,
        .last_name = &last_name,
        .play_stats = &play_stats,
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(&writer, &empty, lists, &records, 0x21, 0x43);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Saves_PutScoreFile(data, size);
    Session_Reset();
    Session_SetShotIndex(2);
    Session_SetDifficulty(2);
    Progress_Reset();
}

static void M_TearDown(void)
{
    Saves_Free();
    NullShell_CloseFiles();
}

static void M_Capture(const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        Progress_AddSpellCardCapture(i, 1);
    }
}

TEST(attempt_stores_the_name_and_counts_for_the_shot_and_every_shot)
{
    SPELL_CARD_RECORD stored = {};
    memset(stored.name, 0xcc, sizeof(stored.name));
    M_SetUp(7, &stored);
    Progress_LoadGameProgress();
    const SPELL_CARD_RECORD *const card = &g_Progress->spell_cards[7];
    Progress_AddSpellCardAttempt(7, "AB");
    CHECK_EQ_STR((const char *)card->name, "AB");
    CHECK_EQ_INT(card->name[3], 0xcc);
    CHECK_EQ_INT(card->attempts[2], 1);
    CHECK_EQ_INT(card->attempts[SCORE_ALL_SHOTS], 1);
    CHECK_EQ_INT(card->checksum, (uint8_t)('A' + 'B' + 2));
    Progress_AddSpellCardAttempt(7, "AB");
    CHECK_EQ_INT(card->attempts[2], 2);
    CHECK_EQ_INT(card->captures[2], 0);
    M_TearDown();
}

TEST(attempt_resets_the_counts_when_the_checksum_does_not_match)
{
    const SPELL_CARD_RECORD stored = {
        .attempts = { [0] = 40 },
        .captures = { [6] = 20 },
        .max_bonus = { [1] = 1000 },
    };
    M_SetUp(3, &stored);
    Progress_LoadGameProgress();
    const SPELL_CARD_RECORD *const card = &g_Progress->spell_cards[3];
    CHECK_EQ_INT(card->attempts[0], 40);
    Progress_AddSpellCardAttempt(3, "X");
    CHECK_EQ_INT(card->attempts[0], 0);
    CHECK_EQ_INT(card->captures[6], 0);
    CHECK_EQ_INT(card->max_bonus[1], 0);
    CHECK_EQ_INT(card->attempts[6], 1);
    M_TearDown();
}

TEST(counts_stop_at_9999)
{
    const SPELL_CARD_RECORD stored = {
        .name = "A",
        .attempts = { [2] = 9999, [6] = 1 },
        .captures = { [6] = 9999 },
        .checksum = (uint8_t)('A' + 9999 + 1 + 9999),
    };
    M_SetUp(0, &stored);
    Progress_LoadGameProgress();
    const SPELL_CARD_RECORD *const card = &g_Progress->spell_cards[0];
    Progress_AddSpellCardAttempt(0, "A");
    Progress_AddSpellCardCapture(0, 10);
    CHECK_EQ_INT(card->attempts[2], 9999);
    CHECK_EQ_INT(card->attempts[6], 2);
    CHECK_EQ_INT(card->captures[6], 9999);
    CHECK_EQ_INT(card->captures[2], 1);
    M_TearDown();
}

TEST(capture_keeps_the_best_bonus_compared_unsigned)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    const SPELL_CARD_RECORD *const card = &g_Progress->spell_cards[9];
    Progress_AddSpellCardCapture(9, 500);
    Progress_AddSpellCardCapture(9, 300);
    CHECK_EQ_INT(card->max_bonus[2], 500);
    CHECK_EQ_INT(card->max_bonus[SCORE_ALL_SHOTS], 500);
    Progress_AddSpellCardCapture(9, -1);
    CHECK_EQ_INT(card->max_bonus[2], 0xffffffff);
    CHECK_EQ_INT(card->captures[2], 3);
    M_TearDown();
}

TEST(replays_count_no_spell_cards)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    Session_SetReplay(true);
    Progress_AddSpellCardAttempt(8, "X");
    Progress_AddSpellCardCapture(8, 1);
    CHECK_EQ_INT(g_Progress->spell_cards[8].attempts[2], 0);
    CHECK_EQ_INT(g_Progress->spell_cards[8].captures[2], 0);
    M_TearDown();
}

TEST(load_game_progress_empties_the_spell_cards)
{
    M_SetUp(0, nullptr);
    Progress_AddSpellCardCapture(5, 1);
    Progress_LoadGameProgress();
    const SPELL_CARD_RECORD *const card = &g_Progress->spell_cards[5];
    CHECK_EQ_INT(card->captures[6], 0);
    CHECK_EQ_INT(card->header.magic, SPELL_CARD_MAGIC);
    CHECK_EQ_INT(card->header.size, 0x78);
    CHECK_EQ_INT(card->index, 5);
    M_TearDown();
}

TEST(restore_puts_back_the_spell_cards_of_the_game_start)
{
    M_SetUp(0, nullptr);
    Progress_LoadGameProgress();
    Progress_AddSpellCardAttempt(5, "X");
    Progress_AddSpellCardCapture(5, 1);
    Progress_RestoreSpellCards();
    CHECK_EQ_INT(g_Progress->spell_cards[5].attempts[6], 0);
    CHECK_EQ_INT(g_Progress->spell_cards[5].captures[6], 0);
    M_TearDown();
}

TEST(load_title_progress_keeps_the_spell_cards)
{
    M_SetUp(0, nullptr);
    Progress_AddSpellCardCapture(5, 1);
    Progress_MarkCleared(0, 0, false);
    Progress_LoadTitleProgress();
    CHECK_EQ_INT(g_Progress->spell_cards[5].captures[6], 1);
    CHECK_EQ_INT(g_Progress->clears[0].no_continues[0], 1);
    M_TearDown();
}

TEST(mark_cleared_returns_whether_the_clear_was_marked)
{
    Progress_Reset();
    CHECK(!Progress_MarkCleared(1, 2, true));
    CHECK_EQ_INT(g_Progress->clears[1].no_continues[2], 0);
    CHECK(Progress_MarkCleared(1, 2, true));
    CHECK(!Progress_MarkCleared(1, 2, false));
    CHECK(Progress_MarkCleared(1, 2, false));
    CHECK_EQ_INT(g_Progress->clears[1].with_continues[2], 99);
}

TEST(mark_cleared_marks_extra_without_continues_only)
{
    Progress_Reset();
    CHECK(!Progress_MarkCleared(1, 4, true));
    CHECK(Progress_MarkCleared(1, 4, false));
    CHECK_EQ_INT(g_Progress->clears[1].no_continues[4], 99);
    CHECK_EQ_INT(g_Progress->clears[1].with_continues[4], 0);
}

TEST(extra_opens_with_a_main_clear_without_continues)
{
    for (int32_t difficulty = 0; difficulty < 4; difficulty++) {
        Progress_Reset();
        Progress_MarkCleared(3, difficulty, false);
        CHECK(Progress_IsExtraUnlocked(3));
        CHECK(!Progress_IsExtraUnlocked(2));
        CHECK(Progress_IsAnyExtraUnlocked());
    }
    Progress_Reset();
    Progress_MarkCleared(3, 4, false);
    Progress_MarkCleared(3, 2, true);
    CHECK(!Progress_IsExtraUnlocked(3));
    CHECK(!Progress_IsAnyExtraUnlocked());
    Progress_MarkCleared(5, 0, false);
    CHECK(Progress_IsAnyExtraUnlocked());
}

TEST(phantasm_opens_for_an_extra_clear_with_60_captures)
{
    Session_Reset();
    Progress_Reset();
    Progress_MarkCleared(2, 4, false);
    Progress_MarkCleared(4, 4, false);
    M_Capture(59);
    Progress_UnlockPhantasm();
    CHECK(!Progress_IsAnyPhantasmUnlocked());
    CHECK(!Progress_IsPhantasmUnlocked(2));
    M_Capture(60);
    CHECK(!Progress_IsAnyPhantasmUnlocked());
    Progress_UnlockPhantasm();
    CHECK(Progress_IsPhantasmUnlocked(2));
    CHECK(Progress_IsPhantasmUnlocked(4));
    CHECK(!Progress_IsPhantasmUnlocked(3));
    CHECK(Progress_IsAnyPhantasmUnlocked());
    Progress_Reset();
    Progress_MarkCleared(5, 5, false);
    CHECK(Progress_IsAnyPhantasmUnlocked());
}

TEST(plays_and_continues_stop_at_999999)
{
    Session_Reset();
    Session_SetShotIndex(3);
    Session_SetDifficulty(1);
    Progress_Reset();
    for (int32_t i = 0; i < 999999; i++) {
        Progress_CountPlay();
    }
    Progress_CountContinue();
    const PLAY_COUNTS *const counts = g_Progress->play_stats.counts;
    CHECK_EQ_INT(counts[1].plays[0], 999999);
    CHECK_EQ_INT(counts[6].plays[4], 999999);
    CHECK_EQ_INT(counts[1].continues, 1);
    CHECK_EQ_INT(counts[6].continues, 1);
    CHECK_EQ_INT(counts[1].retries, 0);
}

TEST(replays_count_no_plays_continues_or_clears)
{
    Session_Reset();
    Session_SetReplay(true);
    Session_SetRetried(true);
    Progress_Reset();
    Progress_CountPlay();
    Progress_CountContinue();
    Progress_CountClear();
    const PLAY_COUNTS *const counts = g_Progress->play_stats.counts;
    CHECK_EQ_INT(counts[6].plays[0], 0);
    CHECK_EQ_INT(counts[6].continues, 0);
    CHECK_EQ_INT(counts[0].clears, 0);
}

TEST(run_time_carries_into_minutes_and_hours)
{
    Progress_Reset();
    Progress_AddRunTime((uint64_t)3661 * 1000 + 500);
    Progress_AddRunTime(600);
    const PLAY_STATS_RECORD *const stats = &g_Progress->play_stats;
    CHECK_EQ_INT(stats->run_hours, 1);
    CHECK_EQ_INT(stats->run_minutes, 1);
    CHECK_EQ_INT(stats->run_seconds, 2);
    CHECK_EQ_INT(stats->run_milliseconds, 100);
}
