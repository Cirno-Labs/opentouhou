#include "replay/recorder.h"
#include "replay/recorder/steps.h"

#include "core/base/string.h"

// Presses nothing for FRAMES frames, or until the step's goal.

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    const bool goal = step->goal.type != RECORDER_GOAL_NONE;
    FAIL_IF(
        goal == (step->arg != nullptr), "wait takes frames or a goal, not %s",
        goal ? "both" : "neither");
    if (goal) {
        return OK;
    }
    uint32_t frames = 0;
    FAIL_IF(
        !Str_ParseU32(step->arg, &frames) || frames > INT32_MAX,
        "%s is not a count", step->arg);
    int32_t *const count = Arena_AllocZ(arena, sizeof(*count));
    *count = (int32_t)frames;
    *args = count;
    return OK;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    if (args != nullptr) {
        RecorderSession_StepN(session, 0, *(const int32_t *)args);
        return OK;
    }
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    while (!RecorderSession_Reached(session, &step->goal)) {
        FAIL_IF(
            RecorderSession_GetFrame(session) >= game->max_frames,
            "the run reached %d frames first", game->max_frames);
        FAIL_IF(
            !RecorderSession_Step(session, 0), "the game quit during the wait");
    }
    return OK;
}

const RECORDER_STEP_KIND g_RecorderWait = {
    .verb = "wait",
    .arg = RECORDER_PART_OPTIONAL,
    .goal = RECORDER_PART_OPTIONAL,
    .parse = M_Parse,
    .play = M_Play,
};
