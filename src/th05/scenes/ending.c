#include "th05/scenes/ending.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static WAIT m_Wait;

static RESULT M_Begin(const SCENE from)
{
    Input_Clear();
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
    Text_Clear(0);
    Palette_Reset();
    Text_SetFont(&g_Assets->font);
    Text_SetGaiji(g_Assets->opening.gaiji);
    MUST(Audio_BeginProcess(PROGRAM_ENDING, &g_Session->options));
    HighScores_BeginProcess(PROGRAM_ENDING);
    Random_Seed(g_Session->seed);
    Wait_Delay(&m_Wait, 100);
    return OK;
}

static void M_Update(void)
{
    if (Wait_Ready(&m_Wait)) {
        const bool cleared = g_Session->end_sequence >= END_SEQUENCE_EXTRA;
        Scene_Notify(
            cleared ? SCENE_EVENT_OPEN_CUTSCENE : SCENE_EVENT_ENTER_SCORE);
    }
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
};
