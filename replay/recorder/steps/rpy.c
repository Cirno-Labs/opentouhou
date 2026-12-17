#include "replay/recorder.h"
#include "replay/recorder/steer.h"
#include "replay/recorder/steps.h"

#include <stdio.h>

// Plays the game's own replay FILE live, `rpy FILE [until GOAL]`, from its
// first stage, which the plan entered, once its load is over: steers the
// generator to the seed that the replay's stage starts on (steer.h), then plays
// each stage's presses and checks that it starts on the replay's seed. Past a
// stage's presses it holds shoot, or skip through a dialogue, up to the next
// stage. Ends at the goal, else once the game is cleared or the run ends;
// losing the last life fails.

static int32_t M_GetFirstStage(const RECORDER_REPLAY *const replay)
{
    for (int32_t s = 0; s < RECORDER_STAGES_MAX; s++) {
        if (replay->stages[s].present) {
            return s;
        }
    }
    return -1;
}

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    FAIL_IF(game->replay == nullptr, "%s plays no replays", game->program);
    const void *data = nullptr;
    size_t size = 0;
    MUST(RecorderPlan_ReadFile(step, step->arg, arena, &data, &size));
    RECORDER_REPLAY *const replay = Arena_AllocZ(arena, sizeof(*replay));
    replay->lives = -1;
    MUST(game->replay->load(data, size, arena, replay), "%s", step->arg);
    FAIL_IF(M_GetFirstStage(replay) < 0, "%s has no stages", step->arg);
    *args = replay;
    return OK;
}

// Gives the presses of the stage's next frame: the replay's while it has
// one, then skip through a dialogue, else shoot.
static uint32_t M_GetPresses(
    const RECORDER_SESSION *const session,
    const RECORDER_REPLAY_STAGE *const stage,
    const RECORDER_STAGE_STATE *const live)
{
    const int32_t index = live->input_index;
    if (index >= 0 && index < stage->count) {
        return stage->presses[index];
    }
    if (live->dialogue) {
        return RecorderSession_GetGame(session)->replay->skip;
    }
    return Bot_GetPresses(
        RecorderSession_GetBot(session), 1u << BOT_ROLE_shoot, 0);
}

// Checks the stage that has just started against the replay's.
static RESULT M_CheckStage(
    const RECORDER_SESSION *const session, const RECORDER_REPLAY *const replay,
    const int32_t slot, const RECORDER_STAGE_STATE *const live)
{
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    const RECORDER_REPLAY_STAGE *const stage = &replay->stages[slot];
    FAIL_IF(!stage->present, "the replay has no stage %s", game->stages[slot]);
    printf(
        "stage %s at frame %d: seed 0x%04x, the replay's 0x%04x\n",
        game->stages[slot], RecorderSession_GetFrame(session), live->seed,
        stage->seed);
    FAIL_IF(
        live->seed != stage->seed,
        "stage %s started on seed 0x%04x, the replay's on 0x%04x",
        game->stages[slot], live->seed, stage->seed);
    return OK;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    const RECORDER_REPLAY *const replay = args;
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    const RECORDER_REPLAY_HOOKS *const hooks = game->replay;
    const int32_t first = M_GetFirstStage(replay);
    RECORDER_STAGE_STATE live = hooks->sample();
    for (int32_t t = 0; !live.running && t < 600; t++) {
        FAIL_IF(!RecorderSession_Step(session, 0), "the game quit");
        live = hooks->sample();
    }
    RECORDER_STATE state = game->sample();
    FAIL_IF(
        !live.running || state.stage != first || live.input_index > 2,
        "rpy starts at the start of stage %s; enter it first (stage %d, "
        "frame %d)",
        game->stages[first], state.stage, live.input_index);
    FAIL_IF(
        replay->lives >= 0 && live.lives != replay->lives,
        "the replay starts with %d lives, the run with %d", replay->lives,
        live.lives);
    if (live.seed != replay->stages[first].seed) {
        MUST(RecorderSteer_ToSeed(session, replay->stages[first].seed));
    }
    int32_t current = -1;
    while (!RecorderSession_Reached(session, &step->goal)) {
        state = game->sample();
        live = hooks->sample();
        if (live.cleared || state.ended) {
            return OK;
        }
        FAIL_IF(
            RecorderSession_GetFrame(session) >= game->max_frames,
            "the run reached %d frames first", game->max_frames);
        uint32_t presses = 0;
        if (live.running && state.stage >= 0
            && state.stage < RECORDER_STAGES_MAX) {
            if (state.stage != current && live.input_index <= 2) {
                current = state.stage;
                MUST(M_CheckStage(session, replay, current, &live));
            }
            if (state.stage == current) {
                presses =
                    M_GetPresses(session, &replay->stages[current], &live);
            }
        }
        FAIL_IF(!RecorderSession_Step(session, presses), "the game quit");
        live = hooks->sample();
        FAIL_IF(
            live.out_of_lives,
            "the run lost its last life at frame %d in stage %s",
            RecorderSession_GetFrame(session), game->stages[current]);
    }
    return OK;
}

const RECORDER_STEP_KIND g_RecorderRpy = {
    .verb = "rpy",
    .arg = RECORDER_PART_REQUIRED,
    .goal = RECORDER_PART_OPTIONAL,
    .parse = M_Parse,
    .play = M_Play,
};
