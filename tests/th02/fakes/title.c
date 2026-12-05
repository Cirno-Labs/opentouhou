#include "tests/th02/fakes/title.h"

#include "tests/th02/fakes/fake.h"
#include "th02/program.h"

#include <string.h>

FAKE_TITLE fake_Title;

RESULT Title_LoadAssets(
    VFS *files, const ALLOCATOR *allocator, TITLE_ASSETS *out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    if (from != SCENE_NONE) {
        Fake_Called("Title_Begin");
    }
    Program_Enter(from);
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Title_Update");
    if (fake_Title.quit) {
        Scene_Request(SCENE_NONE);
    } else if (
        fake_Title.action == TITLE_MENU_START
        || fake_Title.action == TITLE_MENU_EXTRA) {
        Session_Announce();
        Scene_Request(
            g_Session->stage == STAGE_ENDING ? SCENE_ENDING : SCENE_GAMEPLAY);
    }
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};

static RESULT M_OpeningBegin(const SCENE from)
{
    Program_Enter(from);
    const bool demo = from == SCENE_GAMEPLAY && g_Session->demo_num != 0;
    Scene_Request(demo ? SCENE_SCORE_BROWSE : SCENE_TITLE);
    return OK;
}

static void M_OpeningUpdate(void)
{
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_OpeningBegin,
    .update = M_OpeningUpdate,
};
