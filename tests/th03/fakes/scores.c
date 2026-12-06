#include "th03/scenes/scores.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/saves.h"
#include "th03/assets/loaders/scores.h"

#include <string.h>

static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_Scores = &m_Scores;

RESULT Scores_FlushSaves(void)
{
    return OK;
}

RESULT ScoresAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SCORES_ASSETS *const out)
{
    Fake_Called("ScoresAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Scores_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Scores_Update");
}

const SCENE_STRATEGY g_SceneScores = {
    .begin = M_Begin,
    .update = M_Update,
};
