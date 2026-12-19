#include "replay/recorder/game.h"

#include "replay/recorder/session.h"

#include "core/base/utils.h"
#include "core/io/file.h"
#include "core/scene.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

int RecorderScore_Compare(const RECORDER_SCORE a, const RECORDER_SCORE b)
{
    const int32_t count = MIN(a.count, b.count);
    for (int32_t i = 0; i < count; i++) {
        if (a.values[i] != b.values[i]) {
            return a.values[i] < b.values[i] ? -1 : 1;
        }
    }
    return 0;
}

const RECORDER_VALUE g_RecorderDifficulties[4] = {
    { "easy", 3 },
    { "normal", 0 },
    { "hard", 1 },
    { "lunatic", 2 },
};

const RECORDER_VALUE g_RecorderPracticeStages[6] = {
    { "1", 0 }, { "2", 1 }, { "3", 2 }, { "4", 3 }, { "5", 4 }, { "6", 5 },
};

const RECORDER_VALUE g_RecorderShotTypes[2] = {
    { "a", 0 },
    { "b", 1 },
};

int32_t RecorderGame_GetOpenScene(void)
{
    const int32_t depth = g_SceneStack->depth;
    return depth == 0 ? 0 : (int32_t)g_SceneStack->scenes[depth - 1];
}

// Returns the buttons of game's bindings that input holds.
static uint32_t M_GetButtons(
    const RECORDER_GAME *const game, const uint8_t *const input)
{
    const HARNESS_GAME *const harness = game->harness;
    const INPUT_SCHEMA *const schema = game->input_schema;
    uint32_t buttons = 0;
    for (size_t i = 0; i < harness->binding_count; i++) {
        const BINDING *const binding = &harness->bindings[i];
        for (size_t j = 0; j < schema->count; j++) {
            const INPUT_ACTION *const action = &schema->actions[j];
            if (strcmp(action->name, Game_GetAction(binding)) == 0
                && *(const bool *)(input + binding->player * schema->size
                                   + action->offset)) {
                buttons |= binding->mask;
            }
        }
    }
    return buttons;
}

static void M_WriteButtons(
    FILE *const file, const HARNESS_GAME *const harness, const uint32_t buttons)
{
    if (buttons == 0) {
        fputs("none", file);
        return;
    }
    bool first = true;
    for (size_t i = 0; i < harness->binding_count; i++) {
        const BINDING *const binding = &harness->bindings[i];
        if ((buttons & binding->mask) != 0) {
            fprintf(file, "%s%s", first ? "" : "+", binding->name);
            first = false;
        }
    }
}

static void M_WriteStarts(
    FILE *const file, const RECORDER_SESSION *const session,
    const HARNESS_GAME *const harness)
{
    size_t count = 0;
    const START_VALUE *const starts =
        RecorderSession_GetStarts(session, &count);
    for (size_t i = 0; i < count; i++) {
        const COLUMN *const field = &harness->starts[starts[i].field];
        if (field->kind == COLUMN_I32) {
            const int32_t value = (int32_t)starts[i].value;
            fprintf(file, "start %s %" PRId32 "\n", field->name, value);
        } else {
            const uint32_t value = starts[i].value;
            fprintf(file, "start %s %" PRIu32 "\n", field->name, value);
        }
    }
}

RESULT RecorderGame_SaveCase(
    const RECORDER_SESSION *const session, const char *const path,
    const char *const header, const void *const inputs, const int32_t frames)
{
    const RECORDER_GAME *const game = RecorderSession_GetGame(session);
    FILE *file = nullptr;
    MUST(File_CreateText(path, &file));
    if (header != nullptr) {
        fputs(header, file);
    }
    fprintf(file, "frames %" PRId32 "\n", frames);
    M_WriteStarts(file, session, game->harness);
    const size_t size = game->input_schema->size * game->input_schema->players;
    uint32_t held = 0;
    for (int32_t i = 0; i < frames; i++) {
        const uint8_t *const input = (const uint8_t *)inputs + (size_t)i * size;
        const uint32_t buttons = M_GetButtons(game, input);
        if (buttons != held) {
            fprintf(file, "input %" PRId32 " ", i);
            M_WriteButtons(file, game->harness, buttons);
            fputc('\n', file);
            held = buttons;
        }
    }
    const bool failed = ferror(file) != 0;
    FAIL_IF(fclose(file) != 0 || failed, "cannot write %s", path);
    return OK;
}
