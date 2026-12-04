#include "th02/scenes/select.h"

#include "tests/th02/fakes/fake.h"

RESULT Select_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    SELECT_ASSETS *assets)
{
    Fake_Called("Select_Load");
    return OK;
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
