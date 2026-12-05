#include "th02/scenes/options.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

OPTIONS_SAMPLE Options_GetSample(void)
{
    return (OPTIONS_SAMPLE) {};
}

RESULT Options_LoadAssets(
    const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    OPTIONS_ASSETS *out)
{
    memset(out, 0, sizeof(*out));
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
