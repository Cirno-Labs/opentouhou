#include "th01/stage_group.h"

#include "th01/stage_objects.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    const STAGE_GROUP *active;
} STAGE_GROUP_STATE;

static STAGE_GROUP_STATE m_Group;

void StageGroup_Init(void)
{
    memset(&m_Group, 0, sizeof(m_Group));
}

RESULT StageGroup_LoadReader(
    READER *const reader, const uint8_t id, const ALLOCATOR *const allocator,
    STAGE_GROUP *const out)
{
    *out = (STAGE_GROUP) {};
    FAIL_IF(id >= STAGE_GROUP_COUNT, "Invalid stage group ID");
    STAGE_GROUP loaded = { .id = id };
    MUST(Stages_Load(reader, allocator, &loaded.layouts));
    memcpy(loaded.background, "ST0.GRP", sizeof(loaded.background));
    memcpy(loaded.music, "ST0.MDT", sizeof(loaded.music));
    loaded.background[2] = loaded.music[2] = (char)('0' + id);
    *out = loaded;
    return OK;
}

RESULT StageGroup_Load(
    VFS *const files, const uint8_t id, const ALLOCATOR *const allocator,
    STAGE_GROUP *const out)
{
    *out = (STAGE_GROUP) {};
    FAIL_IF(id >= STAGE_GROUP_COUNT, "Invalid stage group ID");
    char name[] = "STAGE0.DAT";
    name[5] = (char)('0' + id);
    READER reader;
    MUST(Vfs_Open(files, name, VFS_IN_MEMORY, &reader));
    RESULT result = StageGroup_LoadReader(&reader, id, allocator, out);
    Reader_Close(&reader);
    return result;
}

void StageGroup_Activate(const STAGE_GROUP *const group)
{
    ASSERT(group != nullptr && group->id < STAGE_GROUP_COUNT);
    ASSERT(group->layouts.stages != nullptr);
    m_Group.active = group;
}

void StageGroup_BeginStage(
    const int16_t stage_id, const bool first_in_group, const PTN *const sprites)
{
    StageObjects_InitPrepared(
        &m_Group.active->layouts, stage_id, first_in_group, sprites);
}
