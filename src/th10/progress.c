#include "th10/progress.h"

#include <string.h>

// The counts at which a record's plays and played calcs stop.
#define M_PLAY_COUNT_MAX 99999
#define M_PLAY_FRAMES_MAX 215999999

static PROGRESS m_Progress;
static bool m_Loaded;

const PROGRESS *const g_Progress = &m_Progress;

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
