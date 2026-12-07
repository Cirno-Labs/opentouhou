#include "th02/assets/loaders/font_assets.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

RESULT FontAssets_Load(TEXT_FONT *font)
{
    Fake_Called("FontAssets_Load");
    return Fake_GetReturn("FontAssets_Load", 0) != 0
        ? FAIL("FontAssets_Load fake failure")
        : OK;
}

void FontAssets_Free(TEXT_FONT *font)
{
    Fake_Called("FontAssets_Free");
}

RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *font, uint32_t code_point, TEXT_GLYPH *out)
{
    Fake_Called("FontAssets_LoadTramGlyph");
    memset(out, 0, sizeof(*out));
    out->advance = 8;
    return OK;
}

RESULT FontAssets_LoadGaiji(const BFNT *bank, TEXT_GLYPH out[256])
{
    Fake_Called("FontAssets_LoadGaiji");
    return OK;
}
