#include "th01/high_scores.h"

#include "th01/session.h"

#include "core/host.h"

static HIGH_SCORES m_HighScores;
// The user files of the load, which the writes go to.
static VFS *m_UserFiles;

const HIGH_SCORES *const g_HighScores = &m_HighScores;

RESULT HighScores_Load(void)
{
    m_UserFiles = Host_GetUserFiles();
    return Saves_LoadHighScores(Host_GetFiles(), m_UserFiles, &m_HighScores);
}

HIGH_SCORES *HighScores_Edit(void)
{
    return &m_HighScores;
}

void HighScores_QueueSave(const int32_t difficulty)
{
    if (m_HighScores.file_states[difficulty] != HIGH_SCORE_FILE_BROKEN) {
        m_HighScores.file_states[difficulty] = HIGH_SCORE_FILE_UNSAVED;
    }
}

void HighScores_SyncSession(void)
{
    const HIGH_SCORE_LIST *const list =
        &m_HighScores.lists[g_Session->settings.difficulty];
    Session_SetTableHighScore((uint32_t)list->entries[0].score);
}

RESULT HighScores_FlushSaves(void)
{
    const RESULT result = Saves_SaveHighScores(m_UserFiles, &m_HighScores);
    for (int32_t difficulty = 0; difficulty < HIGH_SCORE_LIST_COUNT;
         difficulty++) {
        if (m_HighScores.file_states[difficulty] == HIGH_SCORE_FILE_UNSAVED) {
            m_HighScores.file_states[difficulty] = HIGH_SCORE_FILE_SAVED;
        }
    }
    return result;
}
