#include "replay/recorder.h"
#include "replay/recorder/steps.h"

// Opens what a full save has open, `unlock`, on the fresh save that load
// starts from: every stage cleared, so that each title entry, Extra and
// practice stage is open.

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step [[maybe_unused]],
    const RECORDER_GAME *const game, ARENA *const arena [[maybe_unused]],
    void **const args [[maybe_unused]])
{
    FAIL_IF(game->unlock == nullptr, "%s has nothing to unlock", game->program);
    return OK;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    RecorderSession_GetGame(session)->unlock();
    return OK;
}

const RECORDER_STEP_KIND g_RecorderUnlock = {
    .verb = "unlock",
    .parse = M_Parse,
    .play = M_Play,
};
