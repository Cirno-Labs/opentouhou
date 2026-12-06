#include "th02/scenes/options.h"

#include "tests/th02/fakes/fake.h"
#include "th02/assets/loaders/options.h"

#include <string.h>

RESULT OptionsAssets_Load(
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
    Scene_Notify(SCENE_EVENT_DONE);
}

const SCENE_STRATEGY g_SceneOptions = {
    .begin = M_Begin,
    .update = M_Update,
};
