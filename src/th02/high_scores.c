#include "th02/high_scores.h"

#include "shell/game.h"

static HIGH_SCORES m_HighScores;

// The high scores changed since they were last written.
static bool m_SavePending;

const HIGH_SCORES *const g_HighScores = &m_HighScores;

RESULT HighScores_Load(void)
{
    m_SavePending = false;
    return Saves_LoadHighScores(
        Shell_GetFiles(), Shell_GetUserFiles(), &m_HighScores);
}

HIGH_SCORES *HighScores_Edit(void)
{
    return &m_HighScores;
}

void HighScores_QueueSave(void)
{
    m_SavePending = true;
}

int8_t HighScores_MarkClear(
    const uint8_t shot_type, const bool extra, const uint16_t continues_used)
{
    const int8_t place =
        Saves_MarkClear(&m_HighScores, shot_type, extra, continues_used);
    m_SavePending |= place >= 0;
    return place;
}

RESULT HighScores_FlushSaves(void)
{
    if (!m_SavePending) {
        return OK;
    }
    m_SavePending = false;
    return Saves_SaveHighScores(Shell_GetUserFiles(), &m_HighScores);
}

int32_t HighScores_GetMainScore(
    const int32_t internal_score, const uint16_t continues)
{
    return (int32_t)((uint32_t)internal_score * 10u + continues);
}
