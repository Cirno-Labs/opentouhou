#include "th03/assets/selection.h"

RESULT Selection_LoadAssets(
    VFS *const files, const ALLOCATOR *const allocator,
    SELECTION_ASSETS *const assets)
{
    const SPRITE_PIXEL *const pixels =
        Allocator_AllocZ(allocator, 192 * 192 * 2 * sizeof(SPRITE_PIXEL));
    const SPRITE_BANK portrait = { 192, 192, 2, pixels };
    for (size_t i = 0; i < 9; i++) {
        assets->portraits[i] = portrait;
    }
    assets->question = portrait;
    assets->stats = portrait;
    assets->extra = portrait;
    assets->extras = (SPRITE_BANK) { 32, 44, 9, pixels };
    assets->names =
        (BFNT) { .width = 64,
                 .height = 16,
                 .count = 18,
                 .bits_per_pixel = 4,
                 .pixels = Allocator_AllocZ(allocator, 64 * 16 * 18) };
    return OK;
}
