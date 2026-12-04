#include "th02/scenes/options.h"

#include "tests/th02/fakes/fake.h"

void Options_Init(void)
{
    Fake_Called("Options_Init");
}

OPTIONS_SAMPLE Options_GetSample(void)
{
    return (OPTIONS_SAMPLE) {};
}

RESULT Options_Load(
    const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    OPTIONS_ASSETS *assets)
{
    Fake_Called("Options_Load");
    return OK;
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
