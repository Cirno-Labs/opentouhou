#include "th02/assets/loaders/options.h"

#include "core/base/utils.h"

static const char *const m_Reduction[] = {
    "演出",
    "　通常  ",
    "一部軽減",
};

RESULT OptionsAssets_Load(
    const FONTS_GLYPH_LOADER *const font, const ALLOCATOR *const allocator,
    OPTIONS_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Reduction); i++) {
        MUST(Fonts_LoadText(
            font, m_Reduction[i], allocator, &assets->reduction[i]));
    }
    return OK;
}
