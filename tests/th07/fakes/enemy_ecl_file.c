// Implements th07/enemy/ecl/file.h: answers the timeline from
// fake_EclFile and loads no file.
#include "tests/th07/fakes/fake.h"
#include "th07/enemy/ecl/file.h"

FAKE_ECL_FILE fake_EclFile;

RESULT EnemyEcl_Load(void)
{
    return OK;
}

void EnemyEcl_Free(void)
{
}

int32_t EnemyEcl_GetTimelineCount(void)
{
    return fake_EclFile.timeline_count;
}

const ECL_TIMELINE_ENTRY *EnemyEcl_GetTimeline(const int32_t index)
{
    static const ECL_TIMELINE_ENTRY end = { .time = -1 };
    return index < fake_EclFile.timeline_count //
        ? fake_EclFile.timelines[index]
        : &end;
}
