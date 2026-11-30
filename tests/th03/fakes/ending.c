#include "th03/assets/ending.h"

#include <string.h>

RESULT Ending_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const SPRITE_PIXEL *const pixels =
        Allocator_AllocZ(allocator, 16 * 16 * sizeof(SPRITE_PIXEL));
    for (size_t i = 0; i < 12; i++) {
        out->pictures[i] = (SPRITE_BANK) { 16, 16, 1, pixels };
    }
    for (size_t i = 0; i < 10; i++) {
        out->digits[i].advance = 16;
    }
    out->unit.advance = 16;
    return OK;
}
