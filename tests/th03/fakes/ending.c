#include "th03/scenes/ending.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/ending.h"

#include <string.h>

RESULT EndingAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    Fake_Called("EndingAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Ending_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Ending_Update");
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
};
