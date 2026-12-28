#include "th03/scenes/opening.h"

#include "tests/th03/fakes/fake.h"

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Opening_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Opening_Update");
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
};
