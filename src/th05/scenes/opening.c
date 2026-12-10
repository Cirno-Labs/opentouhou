#include "th05/scenes/opening.h"

#include "th05/audio.h"
#include "th05/high_scores.h"
#include "th05/session.h"

// Begins OP's high score and sound processes, the latter with the
// session's modes.
static RESULT M_Begin(const SCENE from)
{
    HighScores_BeginProcess(PROGRAM_OPENING);
    return Audio_BeginProcess(PROGRAM_OPENING, &g_Session->options);
}

static void M_Update(void)
{
}

static void M_End(const SCENE next)
{
    HighScores_EndProcess();
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
};
