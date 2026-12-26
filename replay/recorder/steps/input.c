#include "replay/harness/script.h"
#include "replay/recorder.h"
#include "replay/recorder/steps.h"

#include <string.h>

// Plays a button script from the current frame to EOF or its goal. Only
// frames and input lines are accepted; clocks remain the recorder's.

#define M_ACTIONS_MAX 32

typedef struct {
    int32_t frames;
    const SCRIPT_INPUT *inputs;
    int32_t input_count;
} M_ARGS;

static RESULT M_CheckScript(
    const SCRIPT *const script, const RECORDER_GAME *const game)
{
    FAIL_IF(
        script->frames == 0 || script->frames > INT32_MAX
            || script->frames > (uint32_t)game->max_frames,
        "input needs a length from 1 to %d frames", game->max_frames);
    FAIL_IF(
        script->pads.count != 0 || script->keys.count != 0
            || script->fps.count != 0 || script->dates.count != 0
            || script->clocks.count != 0 || script->starts.count != 0
            || script->backend_options.clock != BACKEND_CLOCK_UNSET
            || script->backend_options.cycles[0] != '\0'
            || script->backend_options.mods[0] != '\0',
        "input accepts only frames and input lines");
    FAIL_IF(
        script->inputs.count > 0
            && script->inputs.items[script->inputs.count - 1].frame
                >= script->frames,
        "input frames must be less than the declared length");
    return OK;
}

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    const INPUT_SCHEMA *const schema = game->input_schema;
    FAIL_IF(
        schema->count > M_ACTIONS_MAX, "%s: input supports at most %d actions",
        step->arg, M_ACTIONS_MAX);
    const void *data;
    size_t size;
    MUST(RecorderPlan_ReadFile(step, step->arg, arena, &data, &size));
    FAIL_IF(
        size != 0 && memchr(data, '\0', size) != nullptr,
        "%s: input contains a NUL byte", step->arg);
    BINDING bindings[M_ACTIONS_MAX] = {};
    for (size_t i = 0; i < schema->count; i++) {
        bindings[i].name = schema->actions[i].name;
        bindings[i].mask = 1u << i;
    }
    const HARNESS_GAME harness = {
        .bindings = bindings,
        .binding_count = schema->count,
    };
    READER reader;
    Reader_OpenBuffer(&reader, data, size, step->arg);
    SCRIPT script = {};
    RESULT result = Script_Read(&reader, &harness, &script);
    Reader_Close(&reader);
    if (IS_OK(result)) {
        result = Result_Prefix(M_CheckScript(&script, game), "%s", step->arg);
    }
    if (IS_OK(result)) {
        M_ARGS *const input = Arena_AllocZ(arena, sizeof(*input));
        input->frames = (int32_t)script.frames;
        input->input_count = script.inputs.count;
        if (input->input_count > 0) {
            const size_t bytes =
                (size_t)input->input_count * sizeof(SCRIPT_INPUT);
            SCRIPT_INPUT *const copy = Arena_Alloc(arena, bytes);
            memcpy(copy, script.inputs.items, bytes);
            input->inputs = copy;
        }
        *args = input;
    }
    Script_Free(&script);
    return result;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    const M_ARGS *const input = args;
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    int32_t index = 0;
    uint32_t buttons = 0;
    for (int32_t frame = 0; frame < input->frames; frame++) {
        if (RecorderSession_Reached(session, &step->goal)) {
            return OK;
        }
        FAIL_IF(
            RecorderSession_GetFrame(session) >= game->max_frames,
            "%s: the run reached %d frames first", step->arg, game->max_frames);
        if (index < input->input_count
            && input->inputs[index].frame == (uint32_t)frame) {
            buttons = input->inputs[index++].buttons;
        }
        FAIL_IF(
            !RecorderSession_Step(session, buttons),
            "%s: the game quit during input playback", step->arg);
    }
    return OK;
}

const RECORDER_STEP_KIND g_RecorderInput = {
    .verb = "input",
    .arg = RECORDER_PART_REQUIRED,
    .goal = RECORDER_PART_OPTIONAL,
    .parse = M_Parse,
    .play = M_Play,
};
