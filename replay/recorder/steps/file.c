#include "replay/recorder.h"
#include "replay/recorder/steps.h"

#include "core/base/utils.h"
#include "core/io/reader.h"

#include <string.h>

// Adds the file at SRC on disk to the game's user files as NAME, `file SRC
// as NAME`, such as a replay for the game's replay menu, as a case's
// files/NAME go there. The parse reads the file; the game loads again with
// it before the plan's first frame.

typedef struct {
    const char *name;
    const void *data;
    size_t size;
} M_ARGS;

static const char *const m_Keys[] = { "as" };

static RESULT M_Parse(
    const RECORDER_PLAN_STEP *const step, const RECORDER_GAME *const game,
    ARENA *const arena, void **const args)
{
    const char *const name = RecorderPlan_GetKey(step, "as");
    FAIL_IF(name == nullptr, "file needs as NAME");
    M_ARGS *const file = Arena_AllocZ(arena, sizeof(*file));
    file->name = name;
    READER reader;
    MUST(Reader_OpenFile(&reader, step->arg));
    size_t size = 0;
    file->data = Reader_ReadCString(&reader, Arena_Allocator(arena), &size);
    file->size = size;
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(result, "%s", step->arg);
    *args = file;
    return OK;
}

static RESULT M_Play(
    RECORDER_SESSION *const session, const RECORDER_PLAN_STEP *const step,
    const void *const args)
{
    const M_ARGS *const file = args;
    return RecorderSession_AddFile(session, file->name, file->data, file->size);
}

const RECORDER_STEP_KIND g_RecorderFile = {
    .verb = "file",
    .arg = RECORDER_PART_REQUIRED,
    .keys = m_Keys,
    .key_count = ARRAY_SIZE(m_Keys),
    .parse = M_Parse,
    .play = M_Play,
};
