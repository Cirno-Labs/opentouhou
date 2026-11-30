#include "th03/assets/scores.h"

#include <string.h>

RESULT Scores_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->background.width = 640;
    out->background.height = 400;
    out->background.pixels = Allocator_AllocZ(allocator, 640 * 400);
    for (size_t rank = 0; rank < 4; rank++) {
        SPRITE_BANK *const bank = &out->ranks[rank];
        bank->width = 320;
        bank->height = 88;
        bank->count = 1;
        bank->pixels =
            Allocator_AllocZ(allocator, 320 * 88 * sizeof(SPRITE_PIXEL));
    }
    for (size_t bank = 0; bank < 2; bank++) {
        BFNT *const font_bank = &out->alphabet[bank];
        font_bank->width = font_bank->height = 32;
        font_bank->count = 49;
        font_bank->bits_per_pixel = 4;
        font_bank->pixels = Allocator_AllocZ(allocator, 32 * 32 * 49);
    }
    return OK;
}
