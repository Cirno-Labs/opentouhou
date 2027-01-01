#pragma once

#include "core/base/types.h"
#include "core/image/pixels.h"

// Scales an in-memory image to a new size.
//
// Scales image to width x height with a bilinear filter.

void Image_Resize(IMAGE *image, int32_t width, int32_t height);

// Scales image by taking the nearest source pixel for each destination pixel.
void Image_ResizeNearest(IMAGE *image, int32_t width, int32_t height);

// Scales image as D3DX's point filter does, taking the source pixel at the
// floor of each scaled position.
void Image_ResizePoint(IMAGE *image, int32_t width, int32_t height);

// Downsamples quantized pixels bit for bit as D3DX 8's triangle filter
// does, with wrapped edges.
void Image_DownsampleTriangle(
    IMAGE *image, int32_t width, int32_t height, IMAGE_DEPTH source_depth,
    IMAGE_DEPTH destination_depth);

// Downsamples as Image_DownsampleTriangle does, but converts each filtered
// value to the destination's depth with Image_QuantizeDithered's pattern.
void Image_DownsampleTriangleDithered(
    IMAGE *image, int32_t width, int32_t height, IMAGE_DEPTH source_depth,
    IMAGE_DEPTH destination_depth);

// Scales quantized pixels with wrapped triangle filtering and supplied
// ordered dither ranks, traversing odd rows from right to left. Supports
// enlargement and mixed-axis scaling.
void Image_ResizeTriangleDithered(
    IMAGE *image, int32_t width, int32_t height, IMAGE_DEPTH source_depth,
    IMAGE_DEPTH destination_depth, const uint8_t ranks[4][4]);
