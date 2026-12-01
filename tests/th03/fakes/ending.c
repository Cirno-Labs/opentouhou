#include "th03/screens/ending.h"

#include "tests/th03/fakes/fake.h"

#include <string.h>

RESULT Ending_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    Fake_Called("Ending_Load");
    memset(out, 0, sizeof(*out));
    return OK;
}

void Ending_Begin(
    const ENDING_ASSETS *const assets, const CUTSCENE_SCRIPT *const story,
    const SESSION *const session, WAIT_CLOCK *const clock)
{
    Fake_Called("Ending_Begin");
    fake_Screens.script = story->count;
}

ENDING_EVENTS Ending_Update(const INPUT_FRAME *const input)
{
    Fake_Called("Ending_Update");
    return fake_Screens.ending;
}
