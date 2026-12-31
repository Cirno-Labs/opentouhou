#include "th11/progress.h"

#include "core/base/assert.h"

#include <string.h>

#define M_PLAY_COUNT_MAX 99999
#define M_PLAY_FRAMES_MAX 215999999
#define M_SPELL_COUNT_MAX 99999

static PROGRESS m_Progress;
static bool m_Loaded;

const PROGRESS *const g_Progress = &m_Progress;

static SPELL_CARD_HISTORY *M_GetSpellCard(
    const int32_t character, const int32_t partner, const int32_t card,
    const bool all)
{
    ASSERT(card >= 0 && card < SPELL_CARD_COUNT);
    const int32_t slot =
        all ? SCORE_ALL_SHOTS : character * SCORE_PARTNER_COUNT + partner;
    return &m_Progress.records[slot].spell_cards[card];
}

void Progress_Reset(void)
{
    memset(&m_Progress, 0, sizeof(m_Progress));
    m_Loaded = false;
}

void Progress_Load(void)
{
    Saves_LoadScoreRecords(m_Progress.records, &m_Progress.settings);
    m_Loaded = true;
}

void Progress_Save(void)
{
    if (m_Loaded) {
        Saves_PutScoreRecords(m_Progress.records, &m_Progress.settings);
    }
}

const SCORE_RECORD *Progress_GetRecord(
    const int32_t character, const int32_t partner)
{
    return &m_Progress.records[character * SCORE_PARTNER_COUNT + partner];
}

void Progress_CountPlay(const int32_t character, const int32_t partner)
{
    SCORE_RECORD *const record =
        &m_Progress.records[character * SCORE_PARTNER_COUNT + partner];
    if (record->play_count < M_PLAY_COUNT_MAX) {
        record->play_count++;
    }
}

void Progress_MarkStageCleared(
    const int32_t character, const int32_t partner, const int32_t difficulty,
    const int32_t stage)
{
    if (difficulty < 0 || difficulty >= SCORE_DIFFICULTY_EXTRA || stage < 1
        || stage > PRACTICE_STAGE_COUNT) {
        return;
    }
    SCORE_RECORD *const record =
        &m_Progress.records[character * SCORE_PARTNER_COUNT + partner];
    PRACTICE_SCORE *const practice = &record->practice[difficulty][stage - 1];
    practice->cleared = true;
    practice->open = true;
}

void Progress_CountClear(
    const int32_t character, const int32_t partner, const int32_t difficulty)
{
    SCORE_RECORD *const record =
        &m_Progress.records[character * SCORE_PARTNER_COUNT + partner];
    if (record->clears[difficulty] < M_PLAY_COUNT_MAX) {
        record->clears[difficulty]++;
    }
}

void Progress_CountPlayFrame(const int32_t character, const int32_t partner)
{
    SCORE_RECORD *const record =
        &m_Progress.records[character * SCORE_PARTNER_COUNT + partner];
    if (record->play_frames < M_PLAY_FRAMES_MAX) {
        record->play_frames++;
    }
}

void Progress_OpenAllPractice(void)
{
    SCORE_SETTINGS *const settings = &m_Progress.settings;
    memset(settings->bad_endings, 0x11, sizeof(settings->bad_endings));
    memset(settings->cleared, 0x11, sizeof(settings->cleared));
    settings->any_cleared = 0x11;
    memset(settings->reserved_23, 0x11, sizeof(settings->reserved_23));
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        SCORE_RECORD *const record = &m_Progress.records[shot];
        for (int32_t d = 0; d < SCORE_DIFFICULTY_EXTRA; d++) {
            for (int32_t s = 0; s < PRACTICE_STAGE_COUNT; s++) {
                record->practice[d][s].open = true;
            }
        }
    }
}

void Progress_SaveHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT],
    const LAST_NAME *const last_name)
{
    for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
        SCORE_RECORD *const record = &m_Progress.records[shot];
        for (int32_t difficulty = 0; difficulty < SCORE_DIFFICULTY_COUNT;
             difficulty++) {
            const HIGH_SCORE *const list = lists[difficulty][shot].entries;
            memcpy(
                record->high_scores[difficulty], list,
                sizeof(record->high_scores[difficulty]));
        }
    }
    Progress_SetLastName(last_name);
    Progress_Save();
}

int32_t Progress_InsertHighScore(
    const int32_t character, const int32_t partner, const int32_t difficulty,
    const HIGH_SCORE *const entry)
{
    HIGH_SCORE *const list =
        m_Progress.records[character * SCORE_PARTNER_COUNT + partner]
            .high_scores[difficulty];
    int32_t row = 0;
    while (row < HIGH_SCORE_LIST_SIZE && list[row].score > entry->score) {
        row++;
    }
    if (row == HIGH_SCORE_LIST_SIZE) {
        return -1;
    }
    const uint8_t reserved = list[row].reserved;
    for (int32_t i = HIGH_SCORE_LIST_SIZE - 1; i > row; i--) {
        list[i] = list[i - 1];
    }
    list[row] = *entry;
    list[row].reserved = reserved;
    return row;
}

void Progress_SetHighScoreName(
    const int32_t character, const int32_t partner, const int32_t difficulty,
    const int32_t entry, const LAST_NAME *const name)
{
    memcpy(
        m_Progress.records[character * SCORE_PARTNER_COUNT + partner]
            .high_scores[difficulty][entry]
            .name,
        name->name, sizeof(name->name));
}

void Progress_SetLastName(const LAST_NAME *const last_name)
{
    memcpy(
        m_Progress.settings.last_name, last_name->name,
        sizeof(m_Progress.settings.last_name));
}

void Progress_KeepPracticeScore(
    const int32_t character, const int32_t partner, const int32_t difficulty,
    const int32_t stage, const int32_t score)
{
    if (difficulty < 0 || difficulty >= SCORE_DIFFICULTY_EXTRA || stage < 1
        || stage > PRACTICE_STAGE_COUNT) {
        return;
    }
    SCORE_RECORD *const record =
        &m_Progress.records[character * SCORE_PARTNER_COUNT + partner];
    PRACTICE_SCORE *const best = &record->practice[difficulty][stage - 1];
    if (score > best->score) {
        best->score = score;
    }
}

bool Progress_HasAnyClear(void)
{
    for (int32_t c = 0; c < SCORE_CHARACTER_COUNT; c++) {
        for (int32_t s = 0; s < SCORE_PARTNER_COUNT; s++) {
            if ((m_Progress.settings.cleared[c][s] & SCORE_ENDING_NORMAL_CLEAR)
                != 0) {
                return true;
            }
        }
    }
    return false;
}

bool Progress_MarkEnding(
    const int32_t character, const int32_t partner, const int32_t difficulty,
    const bool good)
{
    SCORE_SETTINGS *const settings = &m_Progress.settings;
    uint8_t *seen = &settings->bad_endings[character][partner];
    if (good) {
        seen = &settings->cleared[character][partner];
        settings->any_cleared = 1;
    }
    const bool before = *seen != 0;
    *seen = SCORE_ENDING_SEEN;
    if (difficulty >= 1) {
        *seen |= SCORE_ENDING_NORMAL_CLEAR;
    }
    return before;
}

bool Progress_HasSeenGoodEnding(void)
{
    return m_Progress.settings.any_cleared != 0;
}

void Progress_MarkBgmHeard(const int32_t bgm)
{
    if (bgm >= 0 && bgm < SCORE_BGM_COUNT) {
        m_Progress.settings.bgm_heard[bgm] = true;
    }
}

void Progress_CountSpellAttempt(
    const int32_t character, const int32_t partner, const int32_t card,
    const char *const name)
{
    for (int32_t i = 0; i < 2; i++) {
        SPELL_CARD_HISTORY *const history =
            M_GetSpellCard(character, partner, card, i != 0);
        size_t length = 0;
        while (length < sizeof(history->name) - 1 && name[length] != 0) {
            length++;
        }
        memcpy(history->name, name, length);
        history->name[length] = 0;
        if (history->attempts < M_SPELL_COUNT_MAX) {
            history->attempts++;
        }
    }
}

void Progress_CountSpellCapture(
    const int32_t character, const int32_t partner, const int32_t card)
{
    for (int32_t i = 0; i < 2; i++) {
        SPELL_CARD_HISTORY *const history =
            M_GetSpellCard(character, partner, card, i != 0);
        if (history->captures < M_SPELL_COUNT_MAX) {
            history->captures++;
        }
    }
}
