#include "th03/scenes/winner.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/winner.h"

#include <string.h>

RESULT WinnerAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, WINNER_ASSETS *const out)
{
    Fake_Called("WinnerAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Winner_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Winner_Update");
}

const SCENE_STRATEGY g_SceneWinner = {
    .begin = M_Begin,
    .update = M_Update,
};
