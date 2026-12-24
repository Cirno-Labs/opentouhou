#include "th02/assets/loaders/options.h"

#include "th02/strings.h"

#include "core/base/utils.h"

static const STRING m_Reduction[] = {
    STRING_OPTION_EFFECTS,
    STRING_OPTION_EFFECTS_NORMAL,
    STRING_OPTION_EFFECTS_REDUCED,
};

RESULT OptionsAssets_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    OPTIONS_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Reduction); i++) {
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Reduction[i]], allocator, &assets->reduction[i]));
    }
    return OK;
}
