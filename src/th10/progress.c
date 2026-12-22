#include "th10/progress.h"

#include <string.h>

static PROGRESS m_Progress;
const PROGRESS *const g_Progress = &m_Progress;

void Progress_Reset(void)
{
    memset(&m_Progress, 0, sizeof(m_Progress));
}

const SCORE_RECORD *Progress_GetRecord(
    const int32_t character, const int32_t shot_type)
{
    return &m_Progress.records[character * SHOT_TYPE_COUNT + shot_type];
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

void Progress_MarkBgmHeard(const int32_t bgm)
{
    if (bgm >= 0 && bgm < SCORE_BGM_COUNT) {
        m_Progress.settings.bgm_heard[bgm] = true;
    }
}
