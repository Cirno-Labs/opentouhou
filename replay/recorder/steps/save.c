#include "replay/recorder.h"
#include "replay/recorder/steps.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/io/file.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

// Saves the run to the recorder's --out: `save script` writes the input
// script of every frame from boot, `save replay` the game's own replay of
// the frames from the run's start.

typedef enum {
    M_SCRIPT,
    M_REPLAY,
} M_KIND;

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    M_KIND *const kind = Arena_AllocZ(arena, sizeof(*kind));
    if (strcmp(step->arg, "replay") == 0) {
        *kind = M_REPLAY;
    } else {
        FAIL_IF(
            strcmp(step->arg, "script") != 0, "save takes script or replay");
        *kind = M_SCRIPT;
    }
    *args = kind;
    return OK;
}

static void M_WritePresses(
    FILE *const file, const INPUT_SCHEMA *const schema, const uint32_t presses)
{
    if (presses == 0) {
        fputs("none", file);
        return;
    }
    bool first = true;
    for (size_t i = 0; i < schema->count; i++) {
        if ((presses & 1u << i) != 0) {
            fprintf(file, "%s%s", first ? "" : "+", schema->actions[i].name);
            first = false;
        }
    }
}

// Writes the frames and a line at each frame whose presses differ from
// the frame before.
static RESULT M_SaveScript(
    const char *const path, const INPUT_SCHEMA *const schema,
    const uint32_t *const presses, const int32_t count)
{
    FILE *file;
    MUST(File_CreateText(path, &file));
    fprintf(file, "frames %" PRId32 "\n", count);
    uint32_t held = 0;
    for (int32_t i = 0; i < count; i++) {
        if (presses[i] != held) {
            fprintf(file, "input %" PRId32 " ", i);
            M_WritePresses(file, schema, presses[i]);
            fputc('\n', file);
            held = presses[i];
        }
    }
    const bool failed = ferror(file) != 0;
    FAIL_IF(fclose(file) != 0 || failed, "cannot write %s", path);
    return OK;
}

static RESULT M_SaveReplay(
    const RECORDER_SESSION *const session, const char *const path,
    const uint32_t *const presses, const int32_t count)
{
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    FAIL_IF(game->save == nullptr, "%s saves no replay", game->program);
    const int32_t start = RecorderSession_GetRunStart(session);
    const int32_t frames = count - start;
    const size_t size = game->input_schema->size * game->input_schema->players;
    uint8_t *const inputs = Mem_AllocArrZ((size_t)MAX(frames, 1), size);
    for (int32_t i = 0; i < frames; i++) {
        Bot_WritePresses(
            RecorderSession_GetBot(session), presses[start + i],
            inputs + (size_t)i * size);
    }
    const RESULT result = game->save(path, inputs, frames);
    Mem_Free(inputs);
    return result;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    const M_KIND *const kind = args;
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    const char *const path = RecorderSession_GetOutPath(session);
    int32_t count = 0;
    const uint32_t *const presses = RecorderSession_GetPresses(session, &count);
    if (*kind == M_SCRIPT) {
        MUST(M_SaveScript(path, game->input_schema, presses, count));
    } else {
        MUST(M_SaveReplay(session, path, presses, count));
    }
    return OK;
}

const RECORDER_STEP_KIND g_RecorderSave = {
    .verb = "save",
    .arg = RECORDER_PART_REQUIRED,
    .parse = M_Parse,
    .play = M_Play,
};
