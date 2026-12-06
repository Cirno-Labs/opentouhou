#include "th03/high_scores.h"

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

RESULT HighScores_FlushSaves(void)
{
    if (!m_SavePending) {
        return OK;
    }
    m_SavePending = false;
    return Saves_SaveHighScores(Shell_GetUserFiles(), &m_HighScores);
}
