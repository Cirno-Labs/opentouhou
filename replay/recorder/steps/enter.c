#include "replay/recorder.h"
#include "replay/recorder/steps.h"

// Marks the frame where the run starts, from which `save replay` saves the
// game's own replay.

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    RecorderSession_MarkRunStart(session);
    return OK;
}

const RECORDER_STEP_KIND g_RecorderEnter = {
    .verb = "enter",
    .play = M_Play,
};
