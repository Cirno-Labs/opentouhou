#include "th02/ending/images.h"

#include "core/base/assert.h"

void EndingImages_Draw(
    const ENDING_IMAGES *const images, const ENDING_IMAGE image)
{
    ASSERT((uint32_t)image < ENDING_IMAGE_COUNT && g_Grcg->mode == 0);
    const PI_IMAGE *const source = &images->images[image];
    ASSERT(source->pixels != nullptr);
    Video_PutImage8(
        g_Clip, source->pixels, (int16_t)source->width, (int16_t)source->height,
        0, 0);
}

void EndingImages_ApplyPalette(
    const ENDING_IMAGES *const images, const ENDING_IMAGE image)
{
    ASSERT((uint32_t)image < ENDING_IMAGE_COUNT);
    Palette_Import(images->images[image].palette);
    Palette_Show();
}

void EndingImages_Recolor(
    const ENDING_IMAGES *const images, const ENDING_COLOR color)
{
    ASSERT((uint32_t)color < ENDING_COLOR_COUNT);
    READER reader;
    Reader_OpenBuffer(
        &reader, images->colors[color].bytes, images->colors[color].size,
        nullptr);
    const RESULT result = Palette_Recolor(&reader);
    Reader_Close(&reader);
    ASSERT(Result_Ignore(result));
    Palette_Show();
}
