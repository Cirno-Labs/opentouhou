#include "pc98/translator/sheet.h"

#include "pc98/translator/image.h"

#include <string.h>

static void M_Paste(void *const target, const IMAGE *const source)
{
    TranslatorSheet_Image(target, source);
}

void TranslatorSheet_Image(IMAGE *const sheet, const IMAGE *const source)
{
    const size_t count = (size_t)sheet->width * (size_t)sheet->height;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *const rgba = &source->pixels[i * 4];
        uint8_t *const pixel = &sheet->pixels[i * 4];
        const TRANSLATOR_PIXEL kind = TranslatorImage_Pixel(rgba);
        if (kind == TRANSLATOR_PIXEL_CLEAR) {
            memset(pixel, 0, 3);
        } else if (kind == TRANSLATOR_PIXEL_COLOR) {
            memcpy(pixel, rgba, 3);
        }
    }
}

void TranslatorSheet_Edits(const char *const path, IMAGE *const sheet)
{
    TranslatorImage_Load(
        path, sheet->width, sheet->height, true, M_Paste, sheet);
}
