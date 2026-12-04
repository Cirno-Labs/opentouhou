#include "th02/scenes/select.h"

#include "tests/th02/fakes/fake.h"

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
