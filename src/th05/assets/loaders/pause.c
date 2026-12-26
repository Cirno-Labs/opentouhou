#include "th05/assets/loaders/pause.h"

#include <string.h>

RESULT PauseAssets_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    PAUSE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return FontAssets_LoadText(font, "    ", allocator, &out->blank_row);
}
