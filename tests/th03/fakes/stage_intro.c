#include "th03/assets/stage_intro.h"

#include <string.h>

static PI_IMAGE M_Picture(
    const ALLOCATOR *const allocator, const int32_t width, const int32_t height,
    const uint8_t color)
{
    PI_IMAGE image = { .width = width, .height = height };
    image.pixels = Allocator_Alloc(allocator, (size_t)width * height);
    memset(image.pixels, color, (size_t)width * height);
    image.palette[0] = (GFX_COLOR) { 0x50, 0x60, 0x70, 255 };
    return image;
}

RESULT StageIntro_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, STAGE_INTRO_ASSETS *const assets)
{
    for (size_t i = 0; i < 6; i++) {
        assets->backgrounds[i] =
            M_Picture(allocator, 640, i == 0 ? 400 : 96, (uint8_t)(i + 2));
    }
    assets->frame = M_Picture(allocator, 640, 48, 3);
    for (size_t i = 0; i < 5; i++) {
        assets->enemies[i] = M_Picture(allocator, 640, 192, 4);
    }
    for (size_t i = 0; i < 18; i++) {
        assets->shots[i][0] = M_Picture(allocator, 320, 16, 1);
        const int32_t height = i < 2 || (i >= 10 && i <= 13) ? 144 : 128;
        assets->shots[i][1] = M_Picture(allocator, 320, height, 2);
    }
    assets->numbers = (SPRITE_BANK) {
        32, 34, 10,
        Allocator_AllocZ(allocator, 32 * 34 * 10 * sizeof(SPRITE_PIXEL))
    };
    return OK;
}
