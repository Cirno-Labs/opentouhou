#include "replay/recorder.h"
#include "replay/recorder/steps.h"

// Sets start fields of the game's harness, `set FIELD VALUE...`, which the
// game applies as its run starts, as it applies a case's [start]. A step
// after the run's start has no effect on it.

typedef struct {
    const START_VALUE *values;
    size_t count;
} M_ARGS;

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    FAIL_IF(step->key_count == 0, "set needs a start field and its value");
    const HARNESS_GAME *const harness = game->harness;
    START_VALUE *const values =
        Arena_AllocArrZ(arena, step->key_count, sizeof(START_VALUE));
    for (size_t i = 0; i < step->key_count; i++) {
        const char *const name = step->keys[i].key;
        const char *const text = step->keys[i].value;
        const int32_t field = Game_FindStart(harness, name);
        FAIL_IF(field < 0, "%s has no start field %s", harness->id, name);
        const COLUMN_KIND kind = harness->starts[field].kind;
        values[i].field = (uint32_t)field;
        FAIL_IF(
            !Game_ParseValue(kind, text, &values[i].value),
            "%s is not a value of %s", text, name);
    }
    M_ARGS *const set = Arena_AllocZ(arena, sizeof(*set));
    *set = (M_ARGS) { .values = values, .count = step->key_count };
    *args = set;
    return OK;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    const M_ARGS *const set = args;
    for (size_t i = 0; i < set->count; i++) {
        RecorderSession_SetStart(session, set->values[i]);
    }
    return OK;
}

const RECORDER_STEP_KIND g_RecorderSet = {
    .verb = "set",
    .any_keys = true,
    .parse = M_Parse,
    .play = M_Play,
};
