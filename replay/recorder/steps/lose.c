#include "replay/recorder.h"
#include "replay/recorder/steps.h"

// Loses lives on purpose, `lose [until GOAL]`: flies up into the stage
// without shooting, weaving left and right, and skips through a dialogue.
// Ends at the goal, else once the last life is lost.

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step [[maybe_unused]],
    const RECORDER_GAME *const game, ARENA *const arena [[maybe_unused]],
    void **const args [[maybe_unused]])
{
    FAIL_IF(game->replay == nullptr, "%s cannot lose a run", game->program);
    return OK;
}

// Gives the presses of a frame t of the step: up, then up-left, then
// up-right, 40 frames each.
static uint32_t M_GetPresses(
    const RECORDER_SESSION *const session, const int32_t t)
{
    static const BOT_ROLE sides[] = {
        BOT_ROLE_up,
        BOT_ROLE_left,
        BOT_ROLE_right,
    };
    const uint32_t roles = 1u << BOT_ROLE_up | 1u << sides[t % 120 / 40];
    return Bot_GetPresses(RecorderSession_GetBot(session), roles, 0);
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args [[maybe_unused]])
{
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    const bool goal = step->goal.type != RECORDER_GOAL_NONE;
    for (int32_t t = 0;; t++) {
        const RECORDER_STAGE_STATE live = game->replay->sample();
        const bool reached = goal
            ? RecorderSession_Reached(session, &step->goal) //
            : live.out_of_lives;
        if (reached) {
            return OK;
        }
        FAIL_IF(
            RecorderSession_GetFrame(session) >= game->max_frames,
            "the run reached %d frames first", game->max_frames);
        const uint32_t presses =
            live.dialogue ? game->replay->skip : M_GetPresses(session, t);
        FAIL_IF(!RecorderSession_Step(session, presses), "the game quit");
    }
}

const RECORDER_STEP_KIND g_RecorderLose = {
    .verb = "lose",
    .goal = RECORDER_PART_OPTIONAL,
    .parse = M_Parse,
    .play = M_Play,
};
