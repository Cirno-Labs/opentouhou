#include "th04/scenes/ending.h"

#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "pc98/zun/palette.h"

static WAIT m_Wait;

// Clears input, VRAM and text, and starts MAINE's audio and saves; OP ends
// those processes when MAINE returns to it.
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
    const END_SEQUENCE sequence = g_Session->end_sequence;
    if (sequence == END_SEQUENCE_SCORE || sequence == END_SEQUENCE_EXTRA) {
        Wait_Delay(&m_Wait, 100);
    } else {
        Scene_Notify(SCENE_EVENT_OPEN_CUTSCENE);
    }
    return OK;
}

// Runs only on the score route: the cutscene's switch applies as the
// scene begins.
static void M_Update(void)
{
    if (Wait_Ready(&m_Wait)) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    }
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
};
