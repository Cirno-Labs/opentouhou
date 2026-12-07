#include "th04/assets/loaders/pause.h"

#include "th04/display/text.h"

#include "core/base/assert.h"

#include <string.h>

RESULT PauseAssets_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    PAUSE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return Fonts_LoadText(font, "    ", allocator, &out->blank_row);
}

void PauseAssets_Free(
    PAUSE_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    Fonts_FreeText(&assets->blank_row, allocator);
}
