#include "th10/progress.h"

#include "th10/session.h"

#include "core/base/assert.h"

#include <string.h>

// The counts at which a record's plays and played calcs stop.
#define M_PLAY_COUNT_MAX 99999
#define M_PLAY_FRAMES_MAX 215999999
#define M_SPELL_COUNT_MAX 99999

static PROGRESS m_Progress;
static bool m_Loaded;

const PROGRESS *const g_Progress = &m_Progress;

// Returns the history of spell card card in the record of character and
// shot type, or with all set in the record of all shots.
static SPELL_CARD_HISTORY *M_GetSpellCard(
    const int32_t character, const int32_t shot_type, const int32_t card,
    const bool all)
{
    ASSERT(card >= 0 && card < SPELL_CARD_COUNT);
    const int32_t slot =
        all ? SCORE_ALL_SHOTS : character * SHOT_TYPE_COUNT + shot_type;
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
    const int32_t character, const int32_t shot_type)
{
    return &m_Progress.records[character * SHOT_TYPE_COUNT + shot_type];
}

void Progress_CountPlay(const int32_t character, const int32_t shot_type)
{
    SCORE_RECORD *const record =
        &m_Progress.records[character * SHOT_TYPE_COUNT + shot_type];
    if (record->play_count < M_PLAY_COUNT_MAX) {
        record->play_count++;
    }
}

void Progress_MarkStageCleared(void)
{
    const int32_t difficulty = g_Session->run.difficulty;
    if (difficulty == DIFFICULTY_EXTRA) {
        return;
    }
    const int32_t shot =
        g_Session->run.character * SHOT_TYPE_COUNT + g_Session->run.shot_type;
    const int32_t stage = g_Session->run.stage - STAGE_1;
    SCORE_RECORD *const record = &m_Progress.records[shot];
    PRACTICE_SCORE *const practice = &record->practice[difficulty][stage];
    practice->cleared = true;
    practice->open = true;
}

void Progress_CountClear(
    const int32_t character, const int32_t shot_type, const int32_t difficulty)
{
    SCORE_RECORD *const record =
        &m_Progress.records[character * SHOT_TYPE_COUNT + shot_type];
    if (record->clears[difficulty] < M_PLAY_COUNT_MAX) {
        record->clears[difficulty]++;
    }
}

void Progress_CountPlayFrame(const int32_t character, const int32_t shot_type)
{
    SCORE_RECORD *const record =
        &m_Progress.records[character * SHOT_TYPE_COUNT + shot_type];
    if (record->play_frames < M_PLAY_FRAMES_MAX) {
        record->play_frames++;
    }
}

void Progress_OpenAllPractice(void)
{
    SCORE_SETTINGS *const settings = &m_Progress.settings;
    memset(settings->bad_endings, true, sizeof(settings->bad_endings));
    memset(settings->cleared, true, sizeof(settings->cleared));
    settings->any_cleared = true;
    memset(settings->reserved_23, 1, sizeof(settings->reserved_23));
    for (int32_t shot = 0; shot < SCORE_SHOT_COUNT; shot++) {
        SCORE_RECORD *const record = &m_Progress.records[shot];
        for (int32_t d = 0; d < DIFFICULTY_EXTRA; d++) {
            for (int32_t s = 0; s < PRACTICE_STAGE_COUNT; s++) {
                record->practice[d][s].open = true;
            }
        }
    }
}

static SCORE_RECORD *M_GetRunRecord(void)
{
    const int32_t shot =
        g_Session->run.character * SHOT_TYPE_COUNT + g_Session->run.shot_type;
    return &m_Progress.records[shot];
}

void Progress_SaveHighScoreLists(
    const HIGH_SCORE_LIST lists[DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT],
    const LAST_NAME *const last_name)
{
    for (int32_t shot = 0; shot < SCORE_SHOT_SLOT_COUNT; shot++) {
        SCORE_RECORD *const record = &m_Progress.records[shot];
        for (int32_t difficulty = 0; difficulty < DIFFICULTY_COUNT;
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

void Progress_SetLastName(const LAST_NAME *const last_name)
{
    memcpy(
        m_Progress.settings.last_name, last_name->name,
        sizeof(m_Progress.settings.last_name));
}

void Progress_KeepPracticeScore(void)
{
    SCORE_RECORD *const record = M_GetRunRecord();
    PRACTICE_SCORE *const best =
        &record->practice[g_Session->run.difficulty][g_Session->run.stage - 1];
    if (g_Session->score.value > best->score) {
        best->score = g_Session->score.value;
    }
}

bool Progress_HasAnyClear(void)
{
    for (int32_t c = 0; c < CHARACTER_COUNT; c++) {
        for (int32_t s = 0; s < SHOT_TYPE_COUNT; s++) {
            if (m_Progress.settings.cleared[c][s]) {
                return true;
            }
        }
    }
    return false;
}

bool Progress_MarkEnding(
    const int32_t character, const int32_t shot_type, const bool good)
{
    SCORE_SETTINGS *const settings = &m_Progress.settings;
    bool *seen = &settings->bad_endings[character][shot_type];
    if (good) {
        seen = &settings->cleared[character][shot_type];
        settings->any_cleared = true;
    }
    const bool before = *seen;
    *seen = true;
    return before;
}

bool Progress_HasSeenGoodEnding(void)
{
    return m_Progress.settings.any_cleared;
}

void Progress_MarkBgmHeard(const int32_t bgm)
{
    if (bgm >= 0 && bgm < SCORE_BGM_COUNT) {
        m_Progress.settings.bgm_heard[bgm] = true;
    }
}

void Progress_CountSpellAttempt(
    const int32_t character, const int32_t shot_type, const int32_t card,
    const char *const name)
{
    for (int32_t i = 0; i < 2; i++) {
        SPELL_CARD_HISTORY *const history =
            M_GetSpellCard(character, shot_type, card, i != 0);
        const char *const end = memchr(name, 0, sizeof(history->name) - 1);
        const size_t length =
            end != nullptr ? (size_t)(end - name) : sizeof(history->name) - 1;
        memcpy(history->name, name, length);
        history->name[length] = 0;
        if (history->attempts < M_SPELL_COUNT_MAX) {
            history->attempts++;
        }
    }
}

void Progress_CountSpellCapture(
    const int32_t character, const int32_t shot_type, const int32_t card)
{
    for (int32_t i = 0; i < 2; i++) {
        SPELL_CARD_HISTORY *const history =
            M_GetSpellCard(character, shot_type, card, i != 0);
        if (history->captures < M_SPELL_COUNT_MAX) {
            history->captures++;
        }
    }
}
