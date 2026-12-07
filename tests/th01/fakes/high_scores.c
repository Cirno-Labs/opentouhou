#include "th01/high_scores.h"

#include "tests/th01/fakes/fake.h"

static HIGH_SCORES m_HighScores;

const HIGH_SCORES *const g_HighScores = &m_HighScores;

RESULT HighScores_Load(void)
{
    Fake_Called("HighScores_Load");
    return OK;
}

HIGH_SCORES *HighScores_Edit(void)
{
    return &m_HighScores;
}

void HighScores_QueueSave(int32_t difficulty)
{
    Fake_Called("HighScores_QueueSave");
}

void HighScores_SyncSession(void)
{
    Fake_Called("HighScores_SyncSession");
}

RESULT HighScores_FlushSaves(void)
{
    Fake_Called("HighScores_FlushSaves");
    return OK;
}
