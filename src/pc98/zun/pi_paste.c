#include "pc98/zun/pi_paste.h"

#include "core/base/utils.h"

static uint8_t M_NearestColor(
    const PI_IMAGE *const image, const uint8_t *const rgb)
{
    const GFX_COLOR *const palette = image->palette;
    uint8_t nearest = 0;
    int32_t nearest_distance = INT32_MAX;
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(image->palette); i++) {
        const int32_t red = palette[i].red - rgb[0];
        const int32_t green = palette[i].green - rgb[1];
        const int32_t blue = palette[i].blue - rgb[2];
        const int32_t distance = red * red + green * green + blue * blue;
        if (distance < nearest_distance) {
            nearest = (uint8_t)i;
            nearest_distance = distance;
        }
    }
    return nearest;
}

void PiPaste_Image(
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
            image->pixels[to] = M_NearestColor(image, rgba);
        }
    }
}
