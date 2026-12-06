#include "th03/scenes/high_scores.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/high_scores.h"
#include "th03/assets/loaders/saves.h"

#include <string.h>

static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_HighScores = &m_Scores;

RESULT HighScores_FlushSaves(void)
{
    return OK;
}

RESULT HighScoresAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, HIGH_SCORES_ASSETS *const out)
{
    Fake_Called("HighScoresAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("HighScores_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("HighScores_Update");
}

const SCENE_STRATEGY g_SceneHighScores = {
    .begin = M_Begin,
    .update = M_Update,
};
