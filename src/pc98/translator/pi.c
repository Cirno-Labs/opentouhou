#include "pc98/translator/pi.h"

#include "pc98/translator/image.h"

static void M_Paste(void *const target, const IMAGE *const source)
{
    TranslatorPi_Image(target, source);
}

void TranslatorPi_Image(PI_IMAGE *const image, const IMAGE *const source)
{
    const size_t count = (size_t)image->width * (size_t)image->height;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *const rgba = &source->pixels[i * 4];
        if (TranslatorImage_Pixel(rgba) == TRANSLATOR_PIXEL_COLOR) {
            image->pixels[i] =
                TranslatorImage_NearestColor(image->palette, 0, rgba);
        }
    }
}

void TranslatorPi_Edits(const char *const path, PI_IMAGE *const image)
{
    TranslatorImage_Load(
        path, image->width, image->height, false, M_Paste, image);
}
