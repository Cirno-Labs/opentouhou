#include "th02/scenes/high_scores.h"

#include "tests/th02/fakes/fake.h"
#include "th02/assets/loaders/high_scores.h"

#include <string.h>

RESULT HighScoresAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    HIGH_SCORES_ASSETS *out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_BrowseBegin(const SCENE from)
{
    Fake_Called("HighScores_BeginView");
    return OK;
}

static void M_BrowseUpdate(void)
{
    Fake_Called("HighScores_UpdateView");
}

const SCENE_STRATEGY g_SceneHighScores = {
    .begin = M_BrowseBegin,
    .update = M_BrowseUpdate,
};
