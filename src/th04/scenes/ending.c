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
    Wait_BeginProgram();
    Text_SetFont(&g_Assets->font, g_Assets->opening.gaiji);
    MUST(Audio_BeginProcess(PROGRAM_ENDING, &g_Session->options));
    HighScores_BeginProcess(PROGRAM_ENDING);
    const END_SEQUENCE sequence = g_Session->end_sequence;
    Scene_Notify(
        sequence == END_SEQUENCE_SCORE || sequence == END_SEQUENCE_EXTRA
            ? SCENE_EVENT_OPEN_NAME_ENTRY_DELAY
            : SCENE_EVENT_OPEN_CUTSCENE);
    return OK;
}

const SCENE_STRATEGY g_SceneEnding = { .begin = M_Begin };
