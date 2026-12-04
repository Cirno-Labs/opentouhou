#include "th02/scenes/ending.h"

#include "th02/audio.h"
#include "th02/display/draw.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/wait.h"

static RESULT M_Begin(SCENE)
{
    g_Program.run.ending_program = true;
    Wait_BeginProgram();
    Draw_ClipReset();
    g_Program.display.gaiji = g_Program.assets.ending.gaiji;
    HIGH_SCORE_CLEARS clears;
    Saves_GetClears(&g_Program.run.scores, &clears);
    Ending_Begin(
        &g_Program.assets.ending, &g_Program.run.session,
        clears.extra_unlocked);
    return OK;
}

static void M_Update(void)
{
    const bool music_on = Audio_IsMusicOn();
    if (Ending_Update(g_Input, music_on, Audio_GetSongMeasure()).complete) {
        Scene_Request(SCENE_SCORE_ENTRY);
    }
}

const SCENE_STRATEGY g_SceneEnding = {
    .begin = M_Begin,
    .update = M_Update,
};
