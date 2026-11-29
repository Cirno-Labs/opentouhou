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

FONTS_TRAM_LOADER Fonts_GetTramLoader(const TEXT_FONT *font)
{
    Fake_Called("Fonts_GetTramLoader");
    return (FONTS_TRAM_LOADER) {};
}

FONTS_GLYPH_LOADER Fonts_GetGlyphLoader(TEXT_FONT *font)
{
    Fake_Called("Fonts_GetGlyphLoader");
    return (FONTS_GLYPH_LOADER) {};
}
