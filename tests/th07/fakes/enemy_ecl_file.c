// Implements th07/enemy/ecl/file.h: answers the timeline from
// fake_EclFile and loads no file.
#include "tests/th07/fakes/fake.h"
#include "th07/enemy/ecl/file.h"

FAKE_ECL_FILE fake_EclFile;

RESULT Ecl_Load(void)
{
    return OK;
}

void Ecl_Free(void)
{
}

int32_t Ecl_GetTimelineCount(void)
{
    return fake_EclFile.timeline_count;
}

const ECL_TIMELINE_ENTRY *Ecl_GetTimeline(const int32_t index)
{
    static const ECL_TIMELINE_ENTRY end = { .time = -1 };
    return index < fake_EclFile.timeline_count //
        ? fake_EclFile.timelines[index]
        : &end;
}
