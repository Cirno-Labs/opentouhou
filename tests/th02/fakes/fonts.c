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

RESULT Fonts_LoadTramGlyph(
    const TEXT_FONT *font, uint32_t code_point, TEXT_GLYPH *out)
{
    Fake_Called("Fonts_LoadTramGlyph");
    memset(out, 0, sizeof(*out));
    out->advance = 8;
    return OK;
}

RESULT Fonts_LoadGaiji(const BFNT *bank, TEXT_GLYPH out[256])
{
    Fake_Called("Fonts_LoadGaiji");
    return OK;
}
