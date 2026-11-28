#include "th02/assets/fonts.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Fonts_Open(TEXT_FONT *font)
{
    Fake_Called("Fonts_Open");
    return Fake_GetReturn("Fonts_Open", 0) != 0
        ? FAIL("Fonts_Open fake failure")
        : OK;
}

void Fonts_Close(TEXT_FONT *font)
{
    Fake_Called("Fonts_Close");
}

TRAM_FONT Fonts_Tram(const TEXT_FONT *font)
{
    Fake_Called("Fonts_Tram");
    return (TRAM_FONT) {};
}

DRAW_TEXT_FONT Fonts_Graphics(TEXT_FONT *font)
{
    Fake_Called("Fonts_Graphics");
    return (DRAW_TEXT_FONT) {};
}
