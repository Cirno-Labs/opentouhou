#include "pc98/translator/pi.h"

#include "pc98/translator/image.h"

static void M_Paste(
    void *const target, const IMAGE *const source, const int32_t x,
    const int32_t y)
{
    TranslatorPi_Image(target, source, x, y);
}

void TranslatorPi_Image(
    PI_IMAGE *const image, const IMAGE *const source, const int32_t x,
    const int32_t y)
{
    for (int32_t row = 0; row < source->height; row++) {
        const int64_t to_row = (int64_t)y + row;
        if (to_row < 0 || to_row >= image->height) {
            continue;
        }
        for (int32_t column = 0; column < source->width; column++) {
            const int64_t to_column = (int64_t)x + column;
            if (to_column < 0 || to_column >= image->width) {
                continue;
            }
            const size_t from =
                ((size_t)row * (size_t)source->width + column) * 4;
            const uint8_t *const rgba = &source->pixels[from];
            if (rgba[3] < 128) {
                continue;
            }
            const size_t to = (size_t)to_row * (size_t)image->width + to_column;
            image->pixels[to] =
                TranslatorImage_NearestColor(image->palette, 0, rgba);
        }
    }
}

void TranslatorPi_Edits(const char *const path, PI_IMAGE *const image)
{
    TranslatorImage_Load(path, M_Paste, image);
}
