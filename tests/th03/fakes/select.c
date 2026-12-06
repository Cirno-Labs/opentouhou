#include "th03/scenes/select.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/select.h"

#include <string.h>

RESULT SelectAssets_Load(

    VFS *const files, const ALLOCATOR *const allocator,
    SELECT_ASSETS *const out)
{
    Fake_Called("SelectAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void Select_Init(void)
{
    Fake_Called("Select_Init");
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Select_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Select_Update");
}

const SCENE_STRATEGY g_SceneSelect = {
    .begin = M_Begin,
    .update = M_Update,
};
