#include "th05/assets/loaders/game_over.h"

#include <string.h>

// Loads the Game Over screen's erase text.

RESULT GameOverAssets_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    GAME_OVER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return FontAssets_LoadText(font, "  ", allocator, &out->erase);
}
