#include "th03/scenes/opening.h"

#include "th03/input.h"
#include "th03/program.h"
#include "th03/scenes/music_room.h"
#include "th03/scenes/selection.h"

#include "core/base/assert.h"

static RESULT M_Begin(const SCENE from)
{
    Selection_Init();
    MusicRoom_Init();
    Program_Enter(from);
    Input_Reset();
    g_Program.run.title_started = false;
    SESSION *const session = &g_Program.run.session;
    if (session->mode >= SESSION_VERSUS_CPU && session->demo == 0) {
        ASSERT(Result_Ignore(
            Session_BeginVersus(session, session->mode - SESSION_VERSUS_CPU)));
        Scene_Request(SCENE_SELECTION);
    } else {
        Scene_Request(SCENE_TITLE);
    }
    return OK;
}

static void M_Update(void)
{
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
};
