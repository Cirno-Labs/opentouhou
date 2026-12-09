#include "tests/test.h"
#include "th06/progress.h"
#include "th06/saves.h"
#include "th06/session.h"

#include "core/base/memory.h"
#include "core/host/null.h"
#include "core/io/writer.h"

#include <string.h>

// Saves a score file whose spell card index is card, then loads the
// progress from it.
static void M_LoadCard(
    const int32_t index, const SPELL_CARD_HISTORY *const card)
{
    static SPELL_CARD_HISTORY cards[SPELL_CARD_COUNT];
    static CLEARS clears[SCORE_SHOT_COUNT];
    static PRACTICE_SCORE practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                                  [SCORE_PRACTICE_DIFFICULTY_COUNT];
    static HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT];
    CHECK(Result_Ignore(NullHost_OpenFiles(nullptr, nullptr)));
    Saves_Load();
    const SCORE_FILE empty = {};
    Saves_LoadClears(&empty, clears);
    Saves_LoadPractice(&empty, practice);
    memset(cards, 0, sizeof(cards));
    cards[index] = *card;
    cards[index].header.magic = 0x4b544143;
    for (int32_t d = 0; d < SCORE_DIFFICULTY_COUNT; d++) {
        for (int32_t s = 0; s < SCORE_SHOT_COUNT; s++) {
            Saves_ResetHighScores(&lists[d][s], d);
        }
    }
    const SAVES_PROGRESS progress = { cards, clears, practice };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(&writer, &empty, lists, &progress, 0x21, 0x43);
    size_t size;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    Saves_PutScoreFile(data, size);
    Session_Reset();
    Progress_Reset();
    Progress_Load();
}

TEST(attempt_keeps_the_bytes_after_the_name)
{
    SPELL_CARD_HISTORY card = {};
    memset(card.name_bytes, 0xee, sizeof(card.name_bytes));
    M_LoadCard(4, &card);
    Progress_AddSpellCardAttempt(4, "符", 200000);
    const SPELL_CARD_HISTORY *const loaded = &g_Progress->spell_cards[4];
    CHECK_EQ_INT(loaded->name_bytes[0], 0x95);
    CHECK_EQ_INT(loaded->name_bytes[1], 0x84);
    CHECK_EQ_INT(loaded->name_bytes[2], 0);
    CHECK_EQ_INT(loaded->name_bytes[3], 0xee);
    CHECK_EQ_STR(loaded->name, "符");
    CHECK_EQ_INT(loaded->checksum, (0x95 + 0x84) & 0xff);
    CHECK_EQ_INT(loaded->bonus, 200000);
    CHECK_EQ_INT(loaded->attempts, 1);
    Saves_Free();
}

TEST(attempt_resets_the_counts_when_the_name_sum_changes)
{
    const SPELL_CARD_HISTORY card = {
        .checksum = 'A' + 'B',
        .attempts = 7,
        .captures = 3,
        .history = { 1, 2, 3, 0, 0 },
    };
    M_LoadCard(5, &card);
    const SPELL_CARD_HISTORY *const loaded = &g_Progress->spell_cards[5];
    Progress_AddSpellCardAttempt(5, "BA", 10);
    CHECK_EQ_INT(loaded->attempts, 8);
    CHECK_EQ_INT(loaded->captures, 3);
    Progress_AddSpellCardAttempt(5, "ABC", 20);
    CHECK_EQ_INT(loaded->attempts, 1);
    CHECK_EQ_INT(loaded->captures, 0);
    CHECK_EQ_INT(loaded->history[0], 1);
    CHECK_EQ_INT(loaded->checksum, ('A' + 'B' + 'C') & 0xff);
    CHECK_EQ_INT(loaded->bonus, 20);
    Saves_Free();
}

TEST(attempts_stop_at_9999_but_captures_do_not)
{
    const SPELL_CARD_HISTORY card = {
        .checksum = 'X',
        .attempts = 9999,
        .captures = 9999,
    };
    M_LoadCard(6, &card);
    const SPELL_CARD_HISTORY *const loaded = &g_Progress->spell_cards[6];
    Progress_AddSpellCardAttempt(6, "X", 1);
    CHECK_EQ_INT(loaded->attempts, 9999);
    Progress_AddSpellCardCapture(6);
    CHECK_EQ_INT(loaded->captures, 10000);
    Saves_Free();
}

TEST(capture_puts_the_shot_first_in_the_history)
{
    const SPELL_CARD_HISTORY card = { .history = { 1, 2, 3, 0, 1 } };
    M_LoadCard(7, &card);
    const SPELL_CARD_HISTORY *const loaded = &g_Progress->spell_cards[7];
    Session_SetCharacter(1);
    Session_SetShotType(1);
    Progress_AddSpellCardCapture(7);
    CHECK_EQ_INT(loaded->history[0], 3);
    CHECK_EQ_INT(loaded->history[1], 1);
    CHECK_EQ_INT(loaded->history[2], 2);
    CHECK_EQ_INT(loaded->history[3], 3);
    CHECK_EQ_INT(loaded->history[4], 0);
    CHECK_EQ_INT(loaded->captures, 1);
    Saves_Free();
}

TEST(replays_count_no_spell_cards)
{
    const SPELL_CARD_HISTORY card = { .checksum = 'X', .attempts = 2 };
    M_LoadCard(8, &card);
    Session_SetReplay(true);
    Progress_AddSpellCardAttempt(8, "X", 1);
    Progress_AddSpellCardCapture(8);
    CHECK_EQ_INT(g_Progress->spell_cards[8].attempts, 2);
    CHECK_EQ_INT(g_Progress->spell_cards[8].captures, 0);
    Saves_Free();
}

TEST(extra_opens_with_a_normal_to_lunatic_clear_without_continues)
{
    Progress_Reset();
    Progress_MarkCleared(3, 0, false);
    Progress_MarkCleared(3, 2, true);
    CHECK(!Progress_IsExtraUnlocked(3));
    CHECK(!Progress_IsAnyExtraUnlocked());
    for (int32_t difficulty = 1; difficulty <= 3; difficulty++) {
        Progress_Reset();
        Progress_MarkCleared(3, difficulty, false);
        CHECK(Progress_IsExtraUnlocked(3));
        CHECK(!Progress_IsExtraUnlocked(2));
        CHECK(Progress_IsAnyExtraUnlocked());
    }
}

TEST(mark_cleared_returns_whether_the_clear_was_marked)
{
    Progress_Reset();
    CHECK(!Progress_MarkCleared(1, 2, true));
    CHECK_EQ_INT(g_Progress->clears[1].without_continues[2], 0);
    CHECK(Progress_MarkCleared(1, 2, true));
    CHECK(!Progress_MarkCleared(1, 2, false));
    CHECK(Progress_MarkCleared(1, 2, false));
    CHECK_EQ_INT(g_Progress->clears[1].with_continues[2], 99);
}
