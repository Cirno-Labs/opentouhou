#include "th02/assets/loaders/font_assets.h"

#include "tests/th02/fakes/fake.h"

#include "core/base/memory.h"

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

char *FontAssets_EncodeText(const TEXT_FONT *font, const char *text)
{
    Fake_Called("FontAssets_EncodeText");
    return Mem_AllocZ(1);
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *font, const char *text, const ALLOCATOR *allocator,
    FONTS_TEXT *out)
{
    Fake_Called("FontAssets_LoadText");
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT FontAssets_ReadGlyphs(
    READER *reader, size_t byte_size, const TEXT_FONT *font,
    const ALLOCATOR *allocator, FONTS_TEXT *out)
{
    Fake_Called("FontAssets_ReadGlyphs");
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT FontAssets_ReadTramText(
    READER *reader, size_t byte_size, const TEXT_FONT *font,
    const ALLOCATOR *allocator, FONTS_TRAM_TEXT *out)
{
    Fake_Called("FontAssets_ReadTramText");
    memset(out, 0, sizeof(*out));
    return OK;
}
