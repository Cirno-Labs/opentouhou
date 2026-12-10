#include "th05/scenes/opening.h"

#include "th05/audio.h"
#include "th05/session.h"

// Begins OP's sound process with the session's modes.
static RESULT M_Begin(const SCENE from)
{
    return Audio_BeginProcess(PROGRAM_OPENING, &g_Session->options);
}

static void M_Update(void)
{
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_Begin,
    .update = M_Update,
};
