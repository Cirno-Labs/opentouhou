#include "th03/scenes/opening.h"

#include "th03/input.h"
#include "th03/scenes/music_room.h"
#include "th03/scenes/select.h"
#include "th03/scenes/title.h"
#include "th03/session.h"

#include "core/base/assert.h"
#include "core/base/result.h"

static RESULT M_Begin(const SCENE from)
{
    Select_Init();
    MusicRoom_Init();
    Input_Clear();
    Title_Restart();
    const SESSION *const session = g_Session;
    if (session->mode >= SESSION_VERSUS_CPU && session->demo == 0) {
        ASSERT(Result_Ignore(
            Session_BeginVersus(session->mode - SESSION_VERSUS_CPU)));
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
    } else {
        Scene_Notify(SCENE_EVENT_DONE);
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
