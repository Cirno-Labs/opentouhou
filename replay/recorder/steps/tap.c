#include "replay/recorder.h"
#include "replay/recorder/steps.h"

#include "core/base/string.h"
#include "core/base/utils.h"

#include <string.h>

// Holds buttons, named by the game's input schema and joined by '+', for
// hold frames (2 by default), then nothing for wait frames (0 by default),
// repeat times (once by default; 0 taps nothing).

typedef struct {
    uint32_t presses;
    int32_t hold;
    int32_t wait;
    int32_t repeat;
} M_ARGS;

static const char *const m_Keys[] = { "hold", "wait", "repeat" };

static RESULT M_ParseCount(
    const RECORDER_PLAN_STEP *const step, const char *const key,
    const int32_t fallback, int32_t *const out)
{
    const char *const text = RecorderPlan_GetKey(step, key);
    uint32_t value = (uint32_t)fallback;
    FAIL_IF(
        text != nullptr && (!Str_ParseU32(text, &value) || value > INT32_MAX),
        "%s %s is not a count", key, text);
    *out = (int32_t)value;
    return OK;
}

// Reads the buttons of names, such as "shoot+focus", against schema.
static RESULT M_ParsePresses(
    const INPUT_SCHEMA *const schema, const char *const names,
    uint32_t *const out)
{
    const char *at = names;
    while (*at != '\0') {
        const char *const end = strchr(at, '+');
        const size_t size = end != nullptr ? (size_t)(end - at) : strlen(at);
        bool found = false;
        for (size_t i = 0; i < schema->count && !found; i++) {
            const char *const name = schema->actions[i].name;
            if (strlen(name) == size && strncmp(name, at, size) == 0) {
                *out |= 1u << i;
                found = true;
            }
        }
        FAIL_IF(!found, "there is no button %.*s", (int)size, at);
        at += size + (end != nullptr);
    }
    return OK;
}

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    M_ARGS *const tap = Arena_AllocZ(arena, sizeof(*tap));
    MUST(M_ParsePresses(game->input_schema, step->arg, &tap->presses));
    MUST(M_ParseCount(step, "hold", 2, &tap->hold));
    MUST(M_ParseCount(step, "wait", 0, &tap->wait));
    MUST(M_ParseCount(step, "repeat", 1, &tap->repeat));
    *args = tap;
    return OK;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    const M_ARGS *const tap = args;
    for (int32_t i = 0; i < tap->repeat; i++) {
        RecorderSession_Tap(session, tap->presses, tap->hold, tap->wait);
    }
    return OK;
}

const RECORDER_STEP_KIND g_RecorderTap = {
    .verb = "tap",
    .arg = RECORDER_PART_REQUIRED,
    .keys = m_Keys,
    .key_count = ARRAY_SIZE(m_Keys),
    .parse = M_Parse,
    .play = M_Play,
};
