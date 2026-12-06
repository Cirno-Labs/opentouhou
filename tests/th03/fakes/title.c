#include "th03/scenes/title.h"

#include "tests/th03/fakes/fake.h"
#include "th03/assets/loaders/title.h"

#include <string.h>

RESULT TitleAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, TITLE_ASSETS *const out)
{
    Fake_Called("TitleAssets_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_OpeningBegin(const SCENE from)
{
    Fake_Called("Opening_Begin");
    return OK;
}

static void M_OpeningUpdate(void)
{
    Fake_Called("Opening_Update");
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_OpeningBegin,
    .update = M_OpeningUpdate,
};

static RESULT M_Begin(const SCENE from)
{
    Fake_Called("Title_Begin");
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Title_Update");
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};

// No menu runs over the fake title.
const MENU_STRATEGY g_TitleMenu = {};
