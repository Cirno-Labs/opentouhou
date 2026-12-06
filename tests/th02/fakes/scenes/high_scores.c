#include "tests/th02/fakes/scenes/high_scores.h"

#include "tests/th02/fakes/fake.h"
#include "th02/assets/loaders/high_scores.h"
#include "th02/high_scores.h"

#include <string.h>

FAKE_SCORES fake_Scores;

static bool m_Ending;

int32_t HighScores_GetMainScore(int32_t internal_score, uint16_t continues)
{
    Fake_Called("HighScores_GetMainScore");
    return (int32_t)Fake_GetReturn("HighScores_GetMainScore", 0);
}

static void M_EntryUpdate(void)
{
    Fake_Called("HighScores_UpdateEntry");
    if (!fake_Scores.complete) {
        return;
    }
    if (fake_Scores.save_section) {
        HighScores_QueueSave();
    }
    fake_Scores.save_section = false;
    Scene_Notify(m_Ending ? SCENE_EVENT_DONE : SCENE_EVENT_CONTINUE_PROMPT);
}

RESULT HighScoresAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    HIGH_SCORES_ASSETS *out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_EntryBegin(const SCENE from)
{
    Fake_Called("HighScores_BeginEntry");
    m_Ending = from == SCENE_ENDING;
    M_EntryUpdate();
    return OK;
}

const SCENE_STRATEGY g_SceneScoreEntry = {
    .begin = M_EntryBegin,
    .update = M_EntryUpdate,
};

static RESULT M_BrowseBegin(const SCENE from)
{
    Fake_Called("HighScores_BeginView");
    return OK;
}

static void M_BrowseUpdate(void)
{
    Fake_Called("HighScores_UpdateView");
}

const SCENE_STRATEGY g_SceneScoreBrowse = {
    .begin = M_BrowseBegin,
    .update = M_BrowseUpdate,
};
