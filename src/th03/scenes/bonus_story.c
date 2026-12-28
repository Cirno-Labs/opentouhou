#include "th03/scenes/bonus_story.h"

#include "th03/assets/state.h"
#include "th03/cutscene.h"
#include "th03/display/video.h"
#include "th03/input.h"

static void M_Play(const bool first)
{
    const CUTSCENE_EVENTS events = Cutscene_Update(g_Input);
    if (events.sensed && (first || !events.complete)) {
        Input_KeepMerged(g_Input);
    }
    if (events.complete) {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_Begin(const SCENE from)
{
    Video_AccessPage(1);
    Video_Clear();
    Video_AccessPage(0);
    Video_Clear();
    Video_ShowPage(0);
    Cutscene_Begin(&g_Assets->cutscenes.bonus);
    M_Play(true);
    return OK;
}

static void M_Update(void)
{
    M_Play(false);
}

const SCENE_STRATEGY g_SceneBonusStory = {
    .begin = M_Begin,
    .update = M_Update,
};
