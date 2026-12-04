#include "tests/th02/fakes/title.h"

#include "tests/th02/fakes/fake.h"
#include "th02/program.h"

#include "core/base/hook.h"

FAKE_TITLE fake_Title;

TITLE_SAMPLE Title_GetSample(void)
{
    Fake_Called("Title_GetSample");
    return (TITLE_SAMPLE) {};
}

void Title_Init(void)
{
    Fake_Called("Title_Init");
}

MENU_NAV *Title_GetNav(void)
{
    static MENU_NAV nav;
    return &nav;
}

void Title_BeginProgram(void)
{
    Fake_Called("Title_BeginProgram");
}

RESULT Title_Load(
    VFS *files, TEXT_FONT *font, const ALLOCATOR *allocator,
    TITLE_ASSETS *assets)
{
    Fake_Called("Title_Load");
    return Fake_GetReturn("Title_Load", 0) != 0
        ? FAIL("Title_Load fake failure")
        : OK;
}

static RESULT M_Begin(const SCENE from)
{
    if (from != SCENE_NONE) {
        Fake_Called("Title_Begin");
    }
    g_Program.run.ending_program = false;
    return OK;
}

static void M_Update(void)
{
    Fake_Called("Title_Update");
    SESSION *const session = &g_Program.run.session;
    if (fake_Title.quit) {
        Scene_Request(SCENE_NONE);
    } else if (
        fake_Title.action == TITLE_MENU_START
        || fake_Title.action == TITLE_MENU_EXTRA) {
        Hook_Call(PROGRAM_EVENT_START, session);
        Scene_Request(
            session->stage == STAGE_ENDING ? SCENE_ENDING : SCENE_GAMEPLAY);
    } else if (fake_Title.action != TITLE_MENU_NONE) {
        g_Program.run.request = fake_Title.action;
        Scene_Request(SCENE_NONE);
    }
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
};
