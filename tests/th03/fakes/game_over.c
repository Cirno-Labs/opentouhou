#include "th03/assets/game_over.h"

#include <string.h>

RESULT GameOver_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAME_OVER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->continuing.width = out->over.width = 640;
    out->continuing.height = out->over.height = 400;
    out->continuing.pixels = Allocator_AllocZ(allocator, 640 * 400);
    out->over.pixels = Allocator_AllocZ(allocator, 640 * 400);
    out->choices = (SPRITE_BANK) {
        96, 41, 4,
        Allocator_AllocZ(allocator, 96 * 41 * 4 * sizeof(SPRITE_PIXEL))
    };
    for (size_t digit = 0; digit < 4; digit++) {
        out->digits[digit].advance = 8;
    }
    return OK;
}
