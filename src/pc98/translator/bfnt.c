#include "pc98/translator/bfnt.h"

#include "pc98/translator/image.h"

typedef struct {
    BFNT *font;
    const GFX_COLOR *palette;
} M_TARGET;

static void M_Paste(void *const target, const IMAGE *const source)
{
    const M_TARGET *const to = target;
    TranslatorBfnt_Image(to->font, to->palette, source);
}

void TranslatorBfnt_Image(
    BFNT *const font, const GFX_COLOR *const palette, const IMAGE *const source)
{
    for (int32_t row = 0; row < source->height; row++) {
        for (int32_t column = 0; column < source->width; column++) {
            const size_t from =
                ((size_t)row * (size_t)source->width + column) * 4;
            const uint8_t *const rgba = &source->pixels[from];
            const TRANSLATOR_PIXEL pixel = TranslatorImage_Pixel(rgba);
            if (pixel == TRANSLATOR_PIXEL_KEEP) {
                continue;
            }
            const int32_t image = column / font->width;
            const size_t to = ((size_t)image * font->height + row) * font->width
                + column % font->width;
            font->pixels[to] = pixel == TRANSLATOR_PIXEL_CLEAR //
                ? 0
                : font->bits_per_pixel == 1
                    ? 1
                    : TranslatorImage_NearestColor(palette, 1, rgba);
        }
    }
}

void TranslatorBfnt_Edits(
    const char *const path, BFNT *const font, const GFX_COLOR *const palette)
{
    M_TARGET target = { font, palette };
    const int32_t width = font->width * font->count;
    TranslatorImage_Load(path, width, font->height, true, M_Paste, &target);
}
