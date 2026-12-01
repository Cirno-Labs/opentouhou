#include "th02/screens/ending.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

void Ending_Init(void)
{
    Fake_Called("Ending_Init");
}

void Ending_Begin(
    const ENDING_ASSETS *assets, const SESSION *session, bool extra_unlocked)
{
    Fake_Called("Ending_Begin");
}

ENDING_EVENTS Ending_Update(
    const INPUT_SAMPLE *input, bool music_active, uint16_t measure)
{
    Fake_Called("Ending_Update");
    return (ENDING_EVENTS) {
        .complete = Fake_GetReturn("Ending_Update", 0) != 0,
    };
}

RESULT Ending_Load(
    VFS *files, const FONTS_GLYPH_LOADER *font, const ALLOCATOR *allocator,
    ENDING_ASSETS *out)
{
    Fake_Called("Ending_Load");
    return Fake_GetReturn("Ending_Load", 0) != 0
        ? FAIL("Ending_Load fake failure")
        : OK;
}
