#include "th02/display/present.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Present_Init(void)
{
    Fake_Called("Present_Init");
    return Fake_GetReturn("Present_Init", 0) != 0
        ? FAIL("Present_Init fake failure")
        : OK;
}

void Present_Shutdown(void)
{
    Fake_Called("Present_Shutdown");
}

void Present_Draw(
    bool text_visible, const GAIJI *gaiji, const FONTS_TRAM_LOADER *font,
    uint16_t first_cell, bool blink_visible)
{
    Fake_Called("Present_Draw");
}
