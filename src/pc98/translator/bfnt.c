#include "pc98/translator/bfnt.h"

#include "pc98/translator/image.h"

typedef struct {
    BFNT *font;
    const GFX_COLOR *palette;
} M_TARGET;

static void M_Paste(
    void *const target, const IMAGE *const source, const int32_t x,
    const int32_t y)
{
    const M_TARGET *const to = target;
    TranslatorBfnt_Image(to->font, to->palette, source, x, y);
}

void TranslatorBfnt_Image(
    BFNT *const font, const GFX_COLOR *const palette, const IMAGE *const source,
    const int32_t x, const int32_t y)
{
    const int64_t sheet_width = (int64_t)font->width * font->count;
    for (int32_t row = 0; row < source->height; row++) {
        const int64_t to_row = (int64_t)y + row;
        if (to_row < 0 || to_row >= font->height) {
            continue;
        }
        for (int32_t column = 0; column < source->width; column++) {
            const int64_t to_column = (int64_t)x + column;
            if (to_column < 0 || to_column >= sheet_width) {
                continue;
            }
            const size_t from =
                ((size_t)row * (size_t)source->width + column) * 4;
            const uint8_t *const rgba = &source->pixels[from];
            const int64_t image = to_column / font->width;
            const int64_t to = (image * font->height + to_row) * font->width
                + to_column % font->width;
            font->pixels[to] = rgba[3] < 128 //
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
    TranslatorImage_Load(path, M_Paste, &target);
}
