#include "th03/assets/opening.h"

#include <string.h>

RESULT Opening_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, OPENING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->title.width = out->background.width = 640;
    out->title.height = out->background.height = 400;
    out->title.pixels = Allocator_AllocZ(allocator, 640 * 400);
    out->background.pixels = Allocator_AllocZ(allocator, 640 * 400);
    out->window.width = 16;
    out->window.height = 128;
    out->window.count = 3;
    out->window.bits_per_pixel = 4;
    out->window.pixels = Allocator_AllocZ(allocator, 16 * 128 * 3);
    for (size_t i = 0; i < 256; i++) {
        out->gaiji[i].advance = 16;
    }
    out->space.advance = 8;
    return OK;
}
