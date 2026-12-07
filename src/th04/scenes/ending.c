#include "th04/scenes/ending.h"

#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/input.h"
#include "th04/saves.h"
#include "th04/scenes/dialogue.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "pc98/zun/palette.h"

static WAIT m_RegistrationWait;
static bool m_ProcessStarted;

// Scrolls back and clears both VRAM pages, then shows page 0.
static void M_ClearVideo(void)
{
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
}

// Ends MAIN and keeps the statistics of its run in out.
static void M_EndMain(RUN_STATISTICS *const out)
{
    Gameplay_GetStatistics(out);
    Dialogue_End();
    Gameplay_End();
}

void Ending_ReturnToOpening(const SCENE from)
{
    if (!m_ProcessStarted) {
        RUN_STATISTICS statistics;
        M_EndMain(&statistics);
        Session_ReturnToOpening(&statistics);
    } else {
        Ending_End();
        Session_EndEnding();
    }
    M_ClearVideo();
    if (from != SCENE_GAMEPLAY) {
        Text_Clear(0);
    }
    Palette_Init(Video_SetDac);
    Palette_Show();
    Wait_Begin(0);
}

static RESULT M_MaineBegin(const SCENE from)
{
    RUN_STATISTICS statistics;
    M_EndMain(&statistics);
    Input_Clear();
    M_ClearVideo();
    Text_Clear(0);
    Session_EndGameplay(&statistics, g_Session->end_sequence);
    Palette_Init(Video_SetDac);
    Wait_Begin(0);
    Text_SetFont(&g_Assets->font, g_Assets->opening.gaiji);
    MUST(Audio_BeginProcess(PROGRAM_ENDING, &g_Session->options));
    Saves_BeginProcess(PROGRAM_ENDING);
    m_ProcessStarted = true;
    const END_SEQUENCE sequence = g_Session->end_sequence;
    Scene_Notify(
        sequence == END_SEQUENCE_SCORE || sequence == END_SEQUENCE_EXTRA
            ? SCENE_EVENT_OPEN_REGISTRATION_DELAY
            : SCENE_EVENT_OPEN_CUTSCENE);
    return OK;
}

static void M_RegistrationDelayUpdate(void)
{
    if (Wait_IsReady(&m_RegistrationWait)) {
        Scene_Notify(SCENE_EVENT_OPEN_REGISTRATION);
    }
}

static RESULT M_RegistrationDelayBegin(const SCENE from)
{
    Wait_Delay(&m_RegistrationWait, 100);
    return OK;
}

void Ending_End(void)
{
    if (m_ProcessStarted) {
        Saves_EndProcess();
        Audio_EndProcess();
        m_ProcessStarted = false;
    }
}

const SCENE_STRATEGY g_SceneMaine = { .begin = M_MaineBegin };

const SCENE_STRATEGY g_SceneRegistrationDelay = {
    .begin = M_RegistrationDelayBegin,
    .update = M_RegistrationDelayUpdate,
};
