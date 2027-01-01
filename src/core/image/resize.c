#include "core/image/resize.h"

#include "core/base/log.h"
#include "core/image/codec.h"

#include <libswscale/swscale.h>
#include <math.h>
#include <string.h>

static int32_t M_ChannelBits(const IMAGE_DEPTH depth, const int32_t channel)
{
    switch (depth) {
    case IMAGE_DEPTH_A1R5G5B5:
        return channel == 3 ? 1 : 5;
    case IMAGE_DEPTH_A4R4G4B4:
        return 4;
    case IMAGE_DEPTH_R5G6B5:
        return channel == 3 ? 0 : channel == 1 ? 6 : 5;
    case IMAGE_DEPTH_RGB8:
        return channel == 3 ? 0 : 8;
    case IMAGE_DEPTH_RGBA8:
        return 8;
    }
    return 8;
}

static int32_t M_WrapPixel(const int32_t pixel, const int32_t size)
{
    const int32_t wrapped = pixel % size;
    return wrapped < 0 ? wrapped + size : wrapped;
}

typedef struct {
    int32_t index;
    float weight;
} M_TAP;

typedef struct {
    M_TAP *taps;
    int32_t *counts;
    int32_t stride;
} M_TAPS;

static M_TAPS M_BuildTaps(const int32_t source, const int32_t destination)
{
    const float scale = (float)destination / (float)source;
    const float half = 0.5f / scale;
    const int32_t stride = 2 * ((int32_t)ceilf(scale) + 1);
    M_TAPS taps = {
        .taps = Mem_AllocArr((size_t)source * stride, sizeof(M_TAP)),
        .counts = Mem_AllocArr((size_t)source, sizeof(int32_t)),
        .stride = stride,
    };
    for (int32_t p = 0; p < source; p++) {
        M_TAP *const out = &taps.taps[(size_t)p * stride];
        int32_t count = 0;
        int32_t current = -1;
        float sum = 0.0f;
        for (int32_t k = 0; k < 2; k++) {
            const float offset = (float)(k + p) - 0.5f;
            const float start = offset * scale;
            const float end = scale + start;
            for (int32_t i = (int32_t)floorf(start); (float)i < end; i++) {
                const int32_t index = M_WrapPixel(i, destination);
                if (index != current) {
                    if (sum > 0.00001f) {
                        out[count++] = (M_TAP) { current, sum };
                    }
                    sum = 0.0f;
                    current = index;
                }
                const float low = (float)i < start ? start : (float)i;
                const float high = (float)(i + 1) <= end ? (float)(i + 1) : end;
                const float mid = (high + low) * half;
                float value = mid - offset;
                if (k != 0) {
                    value = 1.0f - value;
                }
                const float area = (high - low) * value;
                sum += area;
            }
        }
        if (sum > 0.00001f) {
            out[count++] = (M_TAP) { current, sum };
        }
        taps.counts[p] = count;
    }
    return taps;
}

static void M_FreeTaps(M_TAPS *const taps)
{
    Mem_Free(taps->taps);
    Mem_Free(taps->counts);
}

static float M_ChopToFloat(const double value)
{
    float result = (float)value;
    if (fabs((double)result) > fabs(value)) {
        result = nextafterf(result, 0.0f);
    }
    return result;
}

static float M_UnpackChannel(const uint8_t value, const int32_t bits)
{
    if (bits == 0) {
        return 1.0f;
    }
    const float maximum = (float)((1u << bits) - 1u);
    return (float)(value >> (8 - bits)) * (1.0f / maximum);
}

// Packs a channel as D3DX 8 does: scaled and biased in single precision
// with the FPU rounding toward zero, then truncated.
static uint8_t M_PackChannel(
    const float value, const int32_t bits, const float bias)
{
    if (bits == 0) {
        return 255;
    }
    const uint32_t maximum = (1u << bits) - 1u;
    const float scaled = M_ChopToFloat((double)value * (double)maximum);
    const float biased = M_ChopToFloat((double)scaled + (double)bias);
    uint32_t packed = (uint32_t)biased;
    if (packed > maximum) {
        packed = maximum;
    }
    uint32_t expanded = packed;
    int32_t filled = bits;
    while (filled < 8) {
        expanded = (expanded << bits) | packed;
        filled += bits;
    }
    return (uint8_t)(expanded >> (filled - 8));
}

static void M_Resize(
    IMAGE *const image, const int32_t width, const int32_t height,
    const int flags)
{
    struct SwsContext *const sws = sws_getContext(
        image->width, image->height, AV_PIX_FMT_RGBA, width, height,
        AV_PIX_FMT_RGBA, flags, nullptr, nullptr, nullptr);
    if (sws == nullptr) {
        LOG_FATAL(
            "failed to scale a %dx%d image to %dx%d", image->width,
            image->height, width, height);
    }

    IMAGE result = Image_Create(width, height, image->allocator);
    const uint8_t *const src_planes[4] = { image->pixels };
    const int src_strides[4] = { image->width * 4 };
    uint8_t *const dst_planes[4] = { result.pixels };
    const int dst_strides[4] = { width * 4 };
    sws_scale(
        sws, src_planes, src_strides, 0, image->height, dst_planes,
        dst_strides);
    sws_freeContext(sws);

    Image_Free(image);
    *image = result;
}

static void M_ResizeTriangle(
    IMAGE *const image, const int32_t width, const int32_t height,
    const IMAGE_DEPTH source_depth, const IMAGE_DEPTH destination_depth,
    const uint8_t ranks[4][4], const bool reverse_odd_rows)
{
    if (width < 1 || height < 1) {
        LOG_FATAL("Invalid triangle size: %dx%d", width, height);
    }
    if (width == image->width && height == image->height) {
        if (ranks != nullptr) {
            if (reverse_odd_rows) {
                Image_QuantizeOrdered(image, destination_depth, ranks);
            } else {
                Image_QuantizeDithered(image, destination_depth);
            }
        } else {
            Image_Quantize(image, destination_depth);
        }
        return;
    }
    M_TAPS columns = M_BuildTaps(image->width, width);
    M_TAPS rows = M_BuildTaps(image->height, height);
    float *const sums =
        Mem_AllocArrZ((size_t)width * height * 4, sizeof(float));
    for (int32_t sy = 0; sy < image->height; sy++) {
        const M_TAP *const row_taps = &rows.taps[(size_t)sy * rows.stride];
        for (int32_t sx = 0; sx < image->width; sx++) {
            const uint8_t *const pixel =
                image->pixels + ((size_t)sy * image->width + sx) * 4;
            float source[4];
            for (int32_t c = 0; c < 4; c++) {
                source[c] =
                    M_UnpackChannel(pixel[c], M_ChannelBits(source_depth, c));
            }
            const M_TAP *const column_taps =
                &columns.taps[(size_t)sx * columns.stride];
            for (int32_t j = 0; j < rows.counts[sy]; j++) {
                for (int32_t i = 0; i < columns.counts[sx]; i++) {
                    const float weight =
                        column_taps[i].weight * row_taps[j].weight;
                    float *const sum = sums
                        + ((size_t)row_taps[j].index * width
                           + column_taps[i].index)
                            * 4;
                    for (int32_t c = 0; c < 4; c++) {
                        const float part = weight * source[c];
                        sum[c] += part;
                    }
                }
            }
        }
    }
    IMAGE result = Image_Create(width, height, image->allocator);
    for (int32_t y = 0; y < height; y++) {
        for (int32_t x = 0; x < width; x++) {
            const int32_t column =
                reverse_odd_rows && (y & 1) != 0 ? width - 1 - x : x;
            const float bias = ranks != nullptr
                ? (float)(31 - 2 * ranks[y % 4][column % 4]) / 32.0f
                : 0.5f;
            const size_t at = ((size_t)y * width + x) * 4;
            for (int32_t c = 0; c < 4; c++) {
                result.pixels[at + c] = M_PackChannel(
                    sums[at + c], M_ChannelBits(destination_depth, c), bias);
            }
        }
    }
    M_FreeTaps(&columns);
    M_FreeTaps(&rows);
    Mem_Free(sums);
    Image_Free(image);
    *image = result;
}

void Image_DownsampleTriangle(
    IMAGE *const image, const int32_t width, const int32_t height,
    const IMAGE_DEPTH source_depth, const IMAGE_DEPTH destination_depth)
{
    if (width < 1 || height < 1 || width > image->width
        || height > image->height) {
        LOG_FATAL(
            "Invalid triangle downsampling size: %dx%d from %dx%d", width,
            height, image->width, image->height);
    }
    M_ResizeTriangle(
        image, width, height, source_depth, destination_depth, nullptr, false);
}

void Image_DownsampleTriangleDithered(
    IMAGE *const image, const int32_t width, const int32_t height,
    const IMAGE_DEPTH source_depth, const IMAGE_DEPTH destination_depth)
{
    if (width < 1 || height < 1 || width > image->width
        || height > image->height) {
        LOG_FATAL(
            "Invalid triangle downsampling size: %dx%d from %dx%d", width,
            height, image->width, image->height);
    }
    M_ResizeTriangle(
        image, width, height, source_depth, destination_depth,
        g_ImageDitherRanks, false);
}

void Image_Resize(IMAGE *const image, const int32_t width, const int32_t height)
{
    M_Resize(image, width, height, IMAGE_SWS_FLAGS);
}

void Image_ResizeNearest(
    IMAGE *const image, const int32_t width, const int32_t height)
{
    M_Resize(image, width, height, SWS_POINT | SWS_ACCURATE_RND | SWS_BITEXACT);
}

void Image_ResizePoint(
    IMAGE *const image, const int32_t width, const int32_t height)
{
    // Not M_Resize: swscale's point filter centres each sample, so it picks
    // other pixels.
    IMAGE result = Image_Create(width, height, image->allocator);
    for (int32_t y = 0; y < height; y++) {
        const int32_t from_y = (int32_t)((int64_t)y * image->height / height);
        for (int32_t x = 0; x < width; x++) {
            const int32_t from_x = (int32_t)((int64_t)x * image->width / width);
            const size_t from = (size_t)from_y * image->width + from_x;
            const size_t to = (size_t)y * width + x;
            memcpy(&result.pixels[to * 4], &image->pixels[from * 4], 4);
        }
    }
    Image_Free(image);
    *image = result;
}

void Image_ResizeTriangleDithered(
    IMAGE *const image, const int32_t width, const int32_t height,
    const IMAGE_DEPTH source_depth, const IMAGE_DEPTH destination_depth,
    const uint8_t ranks[4][4])
{
    if (width == image->width && height == image->height
        && source_depth == destination_depth) {
        return;
    }
    M_ResizeTriangle(
        image, width, height, source_depth, destination_depth, ranks, true);
}
