#include "pc98/translator/cdg.h"

#include "pc98/translator/image.h"

static void M_Paste(
    void *const target, const IMAGE *const source, const int32_t x,
    const int32_t y)
{
    TranslatorCdg_Image(target, source, x, y);
}

void TranslatorCdg_Image(
    const CDG_SHEET *const sheet, const IMAGE *const source, const int32_t x,
    const int32_t y)
{
    const int64_t sheet_width = (int64_t)sheet->width * sheet->count;
    for (int32_t row = 0; row < source->height; row++) {
        const int64_t to_row = (int64_t)y + row;
        if (to_row < 0 || to_row >= sheet->height) {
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
            if (rgba[3] < 128 && !sheet->transparent) {
                continue;
            }
            const int32_t color = rgba[3] < 128
                ? TRANSLATOR_CDG_CLEAR
                : TranslatorImage_NearestColor(sheet->palette, 0, rgba);
            sheet->put(
                sheet->context, (int32_t)(to_column / sheet->width),
                (int32_t)(to_column % sheet->width), (int32_t)to_row, color);
        }
    }
}

void TranslatorCdg_Edits(const char *const path, const CDG_SHEET *const sheet)
{
    CDG_SHEET target = *sheet;
    TranslatorImage_Load(path, M_Paste, &target);
}
