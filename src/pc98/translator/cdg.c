#include "pc98/translator/cdg.h"

#include "pc98/translator/image.h"

static void M_Paste(void *const target, const IMAGE *const source)
{
    TranslatorCdg_Image(target, source);
}

void TranslatorCdg_Image(
    const CDG_SHEET *const sheet, const IMAGE *const source)
{
    for (int32_t row = 0; row < source->height; row++) {
        for (int32_t column = 0; column < source->width; column++) {
            const size_t from =
                ((size_t)row * (size_t)source->width + column) * 4;
            const uint8_t *const rgba = &source->pixels[from];
            const TRANSLATOR_PIXEL pixel = TranslatorImage_Pixel(rgba);
            const bool clear = pixel == TRANSLATOR_PIXEL_CLEAR;
            if (pixel == TRANSLATOR_PIXEL_KEEP
                || (clear && !sheet->transparent)) {
                continue;
            }
            const int32_t color = clear
                ? TRANSLATOR_CDG_CLEAR
                : TranslatorImage_NearestColor(sheet->palette, 0, rgba);
            sheet->put(
                sheet->context, column / sheet->width, column % sheet->width,
                row, color);
        }
    }
}

void TranslatorCdg_Edits(const char *const path, const CDG_SHEET *const sheet)
{
    CDG_SHEET target = *sheet;
    const int32_t width = sheet->width * sheet->count;
    TranslatorImage_Load(
        path, width, sheet->height, sheet->transparent, M_Paste, &target);
}
