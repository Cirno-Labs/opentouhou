#include "th03/high_scores.h"

static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_HighScores = &m_Scores;

RESULT HighScores_Load(void)
{
    return OK;
}

HIGH_SCORES *HighScores_Edit(void)
{
    return &m_Scores;
}

void HighScores_QueueSave(void)
{
}

RESULT HighScores_FlushSaves(void)
{
    return OK;
}
