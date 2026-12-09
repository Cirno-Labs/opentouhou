#include "th02/high_scores.h"

#include "core/host.h"

static HIGH_SCORES m_HighScores;

// The high scores changed since they were last written.
static bool m_SavePending;

const HIGH_SCORES *const g_HighScores = &m_HighScores;

RESULT HighScores_Load(void)
{
    m_SavePending = false;
    return Saves_LoadHighScores(
        Host_GetFiles(), Host_GetUserFiles(), &m_HighScores);
}

HIGH_SCORES *HighScores_Edit(void)
{
    return &m_HighScores;
}

void HighScores_QueueSave(void)
{
    m_SavePending = true;
}

void HighScores_MarkClear(const SHOT_TYPE_ID shot_type, const bool extra)
{
    Saves_MarkClear(&m_HighScores, (uint8_t)shot_type, extra);
    m_SavePending = true;
}

RESULT HighScores_FlushSaves(void)
{
    if (!m_SavePending) {
        return OK;
    }
    m_SavePending = false;
    return Saves_SaveHighScores(Host_GetUserFiles(), &m_HighScores);
}

int32_t HighScores_GetMainScore(
    const int32_t internal_score, const uint16_t continues)
{
    return (int32_t)((uint32_t)internal_score * 10u + continues);
}
