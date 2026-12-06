#include "th03/scenes/game_over.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/game_over.h"

#include <string.h>

RESULT GameOverAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAME_OVER_ASSETS *const out)
{
    Fake_Called("GameOverAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("GameOver_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("GameOver_Update");
}

const SCENE_STRATEGY g_SceneGameOver = {
    .begin = M_Begin,
    .update = M_Update,
};
