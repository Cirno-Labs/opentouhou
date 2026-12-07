#include "th02/high_scores.h"

#include "tests/th02/fakes/fake.h"

// A fake th02/high_scores.c: every recorded clear queues a save, which
// HighScores_FlushSaves hands to Saves_SaveHighScores.

static HIGH_SCORES m_HighScores;
static bool m_SavePending;

const HIGH_SCORES *const g_HighScores = &m_HighScores;

RESULT HighScores_Load(void)
{
    m_SavePending = false;
    return OK;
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
    uint8_t shot_type, bool extra, uint16_t continues_used)
{
    m_SavePending = true;
    return 0;
}

RESULT HighScores_FlushSaves(void)
{
    if (!m_SavePending) {
        return OK;
    }
    m_SavePending = false;
    return Saves_SaveHighScores(nullptr, &m_HighScores);
}

int32_t HighScores_GetMainScore(int32_t internal_score, uint16_t continues)
{
    Fake_Called("HighScores_GetMainScore");
    return (int32_t)Fake_GetReturn("HighScores_GetMainScore", 0);
}
