#include "replay/retail/pixels.h"

#include <emmintrin.h>
#include <stddef.h>
#include <string.h>

// Converts width pixels of row, in format, to RGBA8 with full alpha in out.
static void M_ToRgba(
    const PIXELS_FORMAT format, const uint8_t *const row, uint8_t *const out,
    const int32_t width)
{
    if (format == PIXELS_R5G6B5) {
        for (int32_t x = 0; x < width; x++) {
            uint8_t *const pixel = &out[x * 4];
            uint16_t value;
            memcpy(&value, &row[x * 2], sizeof(value));
            const uint8_t r = (value >> 11) & 0x1f;
            const uint8_t g = (value >> 5) & 0x3f;
            const uint8_t b = value & 0x1f;
            pixel[0] = (uint8_t)(r << 3 | r >> 2);
            pixel[1] = (uint8_t)(g << 2 | g >> 4);
            pixel[2] = (uint8_t)(b << 3 | b >> 2);
            pixel[3] = 255;
        }
        return;
    }
    // Swaps blue and red and sets alpha in 4 pixels at a time, with the
    // same masks and shifts as the loop below on each 32-bit lane.
    const __m128i green = _mm_set1_epi32(0x0000ff00);
    const __m128i low = _mm_set1_epi32(0x000000ff);
    const __m128i alpha = _mm_set1_epi32((int32_t)0xff000000u);
    int32_t x = 0;
    for (; x + 4 <= width; x += 4) {
        const __m128i bgra = _mm_loadu_si128((const __m128i *)&row[x * 4]);
        const __m128i red = _mm_and_si128(_mm_srli_epi32(bgra, 16), low);
        const __m128i blue = _mm_slli_epi32(_mm_and_si128(bgra, low), 16);
        const __m128i rgba = _mm_or_si128(
            _mm_or_si128(_mm_and_si128(bgra, green), red),
            _mm_or_si128(blue, alpha));
        _mm_storeu_si128((__m128i *)&out[x * 4], rgba);
    }
    for (; x < width; x++) {
        uint32_t bgra = 0;
        memcpy(&bgra, &row[x * 4], sizeof(bgra));
        const uint32_t rgba = (bgra & 0x0000ff00u)
            | ((bgra & 0x00ff0000u) >> 16) | ((bgra & 0x000000ffu) << 16)
            | 0xff000000u;
        memcpy(&out[x * 4], &rgba, sizeof(rgba));
    }
}

RESULT Pixels_Check(
    const uint32_t format, const int32_t width, const int32_t height,
    const IMAGE *const out)
{
    FAIL_IF(
        format != PIXELS_X8R8G8B8 && format != PIXELS_A8R8G8B8
            && format != PIXELS_R5G6B5,
        "the back buffer has format %d", (int)format);
    FAIL_IF(
        out->pixels != nullptr
            && (out->width != width || out->height != height),
        "the back buffer is %dx%d, not %dx%d", width, height, out->width,
        out->height);
    return OK;
}

void Pixels_ToImage(
    const void *const bits, const int32_t pitch, const PIXELS_FORMAT format,
    const int32_t width, const int32_t height, IMAGE *const out)
{
    if (out->pixels == nullptr) {
        *out = Image_Create(width, height, &g_HeapAllocator);
    }
    for (int32_t y = 0; y < height; y++) {
        M_ToRgba(
            format, (const uint8_t *)bits + (ptrdiff_t)y * pitch,
            &out->pixels[(size_t)y * (size_t)width * 4], width);
    }
}
