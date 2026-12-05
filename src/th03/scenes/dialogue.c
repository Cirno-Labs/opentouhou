#include "th03/scenes/dialogue.h"

#include "th03/assets/state.h"
#include "th03/cutscene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/input.h"
#include "th03/program.h"

#include "core/base/assert.h"

// The first step keeps the input it reads even when the script ends.
static void M_Play(const SCENE next, const bool first)
{
    const CUTSCENE_EVENTS events = Cutscene_Update(g_Input);
    if (events.sensed && (first || !events.complete)) {
        Input_Keep(g_Input, true);
    }
    if (events.complete) {
        Scene_Request(next);
    }
}

static RESULT M_BeginDialogue(const SCENE from)
{
    const SESSION *const session = &g_Program.run.session;
    const int32_t character = Session_GetCharacter(session->paletted[0]);
    ASSERT(character >= 0);
    const uint8_t part = session->stage == STAGE_9 ? 1 : 0;
    Video_SetMode(VIDEO_400_LINES);
    Video_AccessPage(0);
    Video_ShowPage(0);
    Video_Clear();
    Text_Clear(TEXT_WHITE);
    Cutscene_Begin(
        &g_Assets->cutscenes.dialogue[character][part], &g_Program.run.clock);
    Program_Enter(from);
    M_Play(SCENE_STAGE_INTRO, true);
    return OK;
}

static void M_UpdateDialogue(void)
{
    M_Play(SCENE_STAGE_INTRO, false);
}

static RESULT M_BeginBonus(const SCENE from)
{
    Video_AccessPage(1);
    Video_Clear();
    Video_AccessPage(0);
    Video_Clear();
    Video_ShowPage(0);
    Cutscene_Begin(&g_Assets->cutscenes.bonus, &g_Program.run.clock);
    Program_Enter(from);
    M_Play(SCENE_OPENING, true);
    return OK;
}

static void M_UpdateBonus(void)
{
    M_Play(SCENE_OPENING, false);
}

const SCENE_STRATEGY g_SceneDialogue = {
    .begin = M_BeginDialogue,
    .update = M_UpdateDialogue,
};

const SCENE_STRATEGY g_SceneBonus = {
    .begin = M_BeginBonus,
    .update = M_UpdateBonus,
};
