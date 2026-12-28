#include "th03/scenes/dialogue.h"

#include "th03/assets/state.h"
#include "th03/cutscene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/session.h"

#include "core/base/assert.h"

static void M_Play(const bool first)
{
    const CUTSCENE_EVENTS events = Cutscene_Update(g_Input);
    if (events.sensed && (first || !events.complete)) {
        Input_KeepMerged(g_Input);
    }
    if (events.complete) {
        Scene_Notify(SCENE_EVENT_NEXT_STAGE);
    }
}

static RESULT M_Begin(const SCENE from)
{
    const SESSION *const session = g_Session;
    const int32_t character = Session_GetCharacter(session->paletted[0]);
    ASSERT(character >= 0);
    const uint8_t part = session->stage == STAGE_9 ? 1 : 0;
    Video_SetMode(VIDEO_400_LINES);
    Video_AccessPage(0);
    Video_ShowPage(0);
    Video_Clear();
    Text_Clear(TEXT_WHITE);
    Cutscene_Begin(&g_Assets->cutscenes.dialogue[character][part]);
    M_Play(true);
    return OK;
}

static void M_Update(void)
{
    M_Play(false);
}

const SCENE_STRATEGY g_SceneDialogue = {
    .begin = M_Begin,
    .update = M_Update,
};
