#include "th04/scenes/ending.h"

#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/palette.h"
#include "th04/display/text.h"
#include "th04/gameplay.h"
#include "th04/saves.h"
#include "th04/scene_run.h"
#include "th04/scenes/dialogue.h"
#include "th04/session.h"
#include "th04/wait.h"

static void M_EndMain(void)
{
    Dialogue_End();
    g_SceneRun.dialogue_started = false;
    Gameplay_End();
    g_SceneRun.gameplay_started = false;
}

void Ending_ReturnToOpening(const SCENE from)
{
    if (g_SceneRun.gameplay_started) {
        M_EndMain();
        Session_ReturnToOpening(&g_SceneRun.session, &g_SceneRun.statistics);
    } else {
        Saves_EndProcess();
        Audio_EndProcess();
        g_SceneRun.ending_started = false;
        Session_EndEnding(&g_SceneRun.session);
    }
    SceneRun_ClearVideo();
    if (from != SCENE_GAMEPLAY) {
        Text_Clear(0);
    }
    Palette_Init();
    Palette_Show();
    Wait_Begin(&g_SceneRun.clock, 0);
}

static RESULT M_MaineBegin(const SCENE from)
{
    M_EndMain();
    SceneRun_ClearInput();
    SceneRun_ClearVideo();
    Text_Clear(0);
    Session_EndGameplay(
        &g_SceneRun.session, &g_SceneRun.statistics,
        g_SceneRun.session.end_sequence);
    Palette_Init();
    Wait_Begin(&g_SceneRun.clock, 0);
    Text_SetFont(&g_Assets->font, g_Assets->opening.gaiji);
    if (!SceneRun_Check(
            Audio_BeginProcess(PROGRAM_ENDING, &g_SceneRun.session.options))) {
        return OK;
    }
    Saves_BeginProcess(PROGRAM_ENDING);
    g_SceneRun.ending_started = true;
    const END_SEQUENCE sequence = g_SceneRun.session.end_sequence;
    Scene_Notify(
        sequence == END_SEQUENCE_SCORE || sequence == END_SEQUENCE_EXTRA
            ? SCENE_EVENT_OPEN_REGISTRATION_DELAY
            : SCENE_EVENT_OPEN_CUTSCENE);
    return OK;
}

static void M_RegistrationDelayUpdate(void)
{
    if (Wait_IsReady(&g_SceneRun.registration_wait, &g_SceneRun.clock)) {
        Scene_Notify(SCENE_EVENT_OPEN_REGISTRATION);
    }
}

static RESULT M_RegistrationDelayBegin(const SCENE from)
{
    Wait_Delay(&g_SceneRun.registration_wait, &g_SceneRun.clock, 100);
    return OK;
}

const SCENE_STRATEGY g_SceneMaine = { .begin = M_MaineBegin };

const SCENE_STRATEGY g_SceneRegistrationDelay = {
    .begin = M_RegistrationDelayBegin,
    .update = M_RegistrationDelayUpdate,
};
