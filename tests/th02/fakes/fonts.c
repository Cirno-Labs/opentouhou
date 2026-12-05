#include "th02/assets/loaders/fonts.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT Fonts_Load(TEXT_FONT *font)
{
    Fake_Called("Fonts_Load");
    return Fake_GetReturn("Fonts_Load", 0) != 0
        ? FAIL("Fonts_Load fake failure")
        : OK;
}

void Fonts_Free(TEXT_FONT *font)
{
    Fake_Called("Fonts_Free");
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
