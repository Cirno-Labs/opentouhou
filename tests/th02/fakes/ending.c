#include "th02/scenes/ending.h"

#include "tests/th02/fakes/fake.h"
#include "th02/assets/loaders/ending.h"
#include "th02/program.h"

#include <string.h>

RESULT EndingAssets_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Ending_Begin");
    Program_Enter(from);
    return OK;
}

// Hands over to the score entry when the test returns 1 for Ending_Update.
static void M_Update(void)
{
    Fake_Called("Ending_Update");
    if (Fake_GetReturn("Ending_Update", 0) != 0) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    }
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
};
