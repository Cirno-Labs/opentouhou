#include "th03/scenes/selection.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/selection.h"

#include <string.h>

RESULT SelectionAssets_Load(

    VFS *const files, const ALLOCATOR *const allocator,
    SELECTION_ASSETS *const out)
{
    Fake_Called("SelectionAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void Selection_Init(void)
{
    Fake_Called("Selection_Init");
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Selection_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Selection_Update");
}

const SCENE_STRATEGY g_SceneSelection = {
    .begin = M_Begin,
    .update = M_Update,
};
