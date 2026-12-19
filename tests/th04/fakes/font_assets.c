#include "tests/th04/fakes/font_assets.h"

#include "th04/assets/loaders/font_assets.h"

#include <string.h>

static bool m_FailLoad;
static bool m_Loaded;

void FakeFontAssets_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

bool FakeFontAssets_IsLoaded(void)
{
    return m_Loaded;
}

RESULT FontAssets_Load(TEXT_FONT *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic font failure");
    m_Loaded = true;
    return OK;
}

void FontAssets_Free(TEXT_FONT *const font)
{
    memset(font, 0, sizeof(*font));
    m_Loaded = false;
}

RESULT FontAssets_LoadGlyph(
    const TEXT_FONT *const font, const char *const character,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT FontAssets_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT FontAssets_LoadTramGlyph(
    const TEXT_FONT *const font, const uint32_t code_point,
    TEXT_GLYPH *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

RESULT FontAssets_LoadGaiji(const BFNT *const bank, TEXT_GLYPH out[256])
{
    memset(out, 0, 256 * sizeof(*out));
    return OK;
}
