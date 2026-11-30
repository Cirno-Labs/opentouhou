#include "th03/assets/winner.h"

#include <string.h>

RESULT Winner_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, WINNER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const SPRITE_PIXEL *const pixels =
        Allocator_AllocZ(allocator, 256 * 72 * 5 * sizeof(SPRITE_PIXEL));
    out->logo = (SPRITE_BANK) { 256, 72, 5, pixels };
    out->final_logo = (SPRITE_BANK) { 256, 72, 1, pixels };
    return OK;
}
