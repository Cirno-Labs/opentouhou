#include "replay/recorder/session.h"

#include "replay/harness/staged.h"
#include "replay/recorder.h"
#include "replay/recorder/user_files.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/host/sdl/data.h"
#include "core/vfs.h"

#include <string.h>

// Holds more start values than any game has start fields.
#define RECORDER_START_MAX 32
// Holds more files than a plan adds.
#define RECORDER_FILE_MAX 16

struct RECORDER_SESSION {
    const RECORDER_GAME *game;
    const BOT *bot;
    RECORDER_SESSION_FILES files;
    START_VALUE starts[RECORDER_START_MAX];
    size_t start_count;
    // The files that `file` steps add to the game's user files.
    STAGED_FILE added[RECORDER_FILE_MAX];
    size_t added_count;
    uint32_t *presses;
    int32_t count;
    int32_t capacity;
    int32_t frame;
    int32_t run_start;
    void *input;
    // The game's load ran, so its unload is due.
    bool loaded;
};

static void M_Unload(RECORDER_SESSION *const s)
{
    if (s->loaded) {
        s->game->unload();
        s->loaded = false;
    }
}

static RESULT M_Load(RECORDER_SESSION *const s)
{
    M_Unload(s);
    const GAME_DESC *const desc = s->game->desc;
    const char *const marker =
        desc->data_file_count > 0 ? desc->data_files[0] : nullptr;
    MUST(NullHost_OpenFiles(nullptr, nullptr));
    MUST(SdlHost_MountData(Host_GetFiles(), s->files.data, marker));
    for (size_t i = 0; i < s->game->private_count; i++) {
        Vfs_Hide(
            Host_GetFiles(), s->game->private_paths[i], SDLHOST_DATA_PRIORITY);
    }
    if (s->added_count > 0) {
        VFS_SOURCE *const source =
            Staged_CreateSource(s->added, s->added_count);
        Vfs_MountSource(Host_GetUserFiles(), "", source, 0);
    }
    RecorderUserFiles_Mount();
    RecorderHost_ResetClock();
    s->frame = 0;
    s->loaded = true;
    return s->game->load(s);
}

// Plays the script's frames up to end without changing them.
static RESULT M_PlayTo(RECORDER_SESSION *const s, const int32_t end)
{
    while (s->frame < end) {
        Bot_WritePresses(s->bot, s->presses[s->frame], s->input);
        s->frame++;
        FAIL_IF(!s->game->tick(s->input), "the game quit during the run");
    }
    return OK;
}

RESULT RecorderSession_Create(
    const RECORDER_GAME *const game, const BOT *const bot,
    const RECORDER_SESSION_FILES *const files, RECORDER_SESSION **const out)
{
    RECORDER_SESSION *const s = Mem_AllocZ(sizeof(*s));
    s->game = game;
    s->bot = bot;
    s->files = *files;
    s->input =
        Mem_AllocZ(game->input_schema->size * game->input_schema->players);
    *out = s;
    return M_Load(s);
}

void RecorderSession_Destroy(RECORDER_SESSION *const s)
{
    if (s == nullptr) {
        return;
    }
    M_Unload(s);
    Mem_Free(s->presses);
    Mem_Free(s->input);
    Mem_Free(s);
}

const RECORDER_GAME *RecorderSession_GetGame(const RECORDER_SESSION *const s)
{
    return s->game;
}

const BOT *RecorderSession_GetBot(const RECORDER_SESSION *const s)
{
    return s->bot;
}

const char *RecorderSession_GetOutPath(const RECORDER_SESSION *const s)
{
    return s->files.out;
}

int32_t RecorderSession_GetFrame(const RECORDER_SESSION *const s)
{
    return s->frame;
}

const uint32_t *RecorderSession_GetPresses(
    const RECORDER_SESSION *const s, int32_t *const count)
{
    *count = s->count;
    return s->presses;
}

int32_t RecorderSession_GetRunStart(const RECORDER_SESSION *const s)
{
    return s->run_start;
}

void RecorderSession_MarkRunStart(RECORDER_SESSION *const s)
{
    s->run_start = s->frame;
}

RESULT RecorderSession_AddFile(
    RECORDER_SESSION *const s, const char *const path, const void *const data,
    const size_t size)
{
    FAIL_IF(s->frame > 0, "a file comes before the steps that play");
    FAIL_IF(
        s->added_count == RECORDER_FILE_MAX, "the plan adds too many files");
    s->added[s->added_count++] = (STAGED_FILE) { path, data, size };
    return M_Load(s);
}

void RecorderSession_SetStart(
    RECORDER_SESSION *const s, const START_VALUE value)
{
    size_t at = 0;
    while (at < s->start_count && s->starts[at].field < value.field) {
        at++;
    }
    if (at < s->start_count && s->starts[at].field == value.field) {
        s->starts[at] = value;
        return;
    }
    if (s->start_count == RECORDER_START_MAX) {
        return;
    }
    memmove(
        &s->starts[at + 1], &s->starts[at],
        (s->start_count - at) * sizeof(START_VALUE));
    s->starts[at] = value;
    s->start_count++;
}

const START_VALUE *RecorderSession_GetStarts(
    const RECORDER_SESSION *const s, size_t *const count)
{
    *count = s->start_count;
    return s->starts;
}

bool RecorderSession_Step(RECORDER_SESSION *const s, const uint32_t presses)
{
    if (s->frame >= s->capacity) {
        s->capacity = s->capacity > 0 ? s->capacity * 2 : 4096;
        s->presses =
            Mem_ReallocArr(s->presses, (size_t)s->capacity, sizeof(uint32_t));
    }
    s->presses[s->frame++] = presses;
    s->count = s->frame > s->count ? s->frame : s->count;
    Bot_WritePresses(s->bot, presses, s->input);
    return s->game->tick(s->input);
}

void RecorderSession_StepN(
    RECORDER_SESSION *const s, const uint32_t presses, const int32_t n)
{
    for (int32_t i = 0; i < n; i++) {
        RecorderSession_Step(s, presses);
    }
}

void RecorderSession_Tap(
    RECORDER_SESSION *const s, const uint32_t presses, const int32_t hold,
    const int32_t wait)
{
    RecorderSession_StepN(s, presses, hold);
    RecorderSession_StepN(s, 0, wait);
}

void RecorderSession_TapAt(
    RECORDER_SESSION *const s, const int32_t frame, const uint32_t presses)
{
    RecorderSession_StepN(s, 0, frame - s->frame);
    RecorderSession_StepN(s, presses, 2);
}

bool RecorderSession_Reached(
    const RECORDER_SESSION *const s, const RECORDER_GOAL *const goal)
{
    if (goal->type == RECORDER_GOAL_FRAME) {
        return s->frame >= goal->value;
    }
    const RECORDER_STATE state = s->game->sample();
    switch (goal->type) {
    case RECORDER_GOAL_STAGE:
        return state.playing && state.stage >= goal->value;
    case RECORDER_GOAL_SCORE:
        return state.score.values[0] >= goal->value;
    case RECORDER_GOAL_SCENE:
        return RecorderGame_GetOpenScene() == goal->value;
    case RECORDER_GOAL_NONE:
    case RECORDER_GOAL_FRAME:
        break;
    }
    return false;
}

RESULT RecorderSession_Replay(RECORDER_SESSION *const s)
{
    const int32_t end = s->count;
    MUST(M_Load(s));
    return M_PlayTo(s, end);
}
