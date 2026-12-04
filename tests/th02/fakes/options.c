#include "th02/scenes/options.h"

#include "tests/th02/fakes/fake.h"

OPTIONS_SAMPLE Options_GetSample(void)
{
    return (OPTIONS_SAMPLE) {};
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Options_Begin");
    return OK;
}

// Pops at once.
static void M_Update(void)
{
    Fake_Called("Options_Update");
    Scene_Pop();
}

const SCENE_STRATEGY g_SceneOptions = {
    .begin = M_Begin,
    .update = M_Update,
};
