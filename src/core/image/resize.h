#pragma once

#include "core/base/types.h"
#include "core/image/pixels.h"

// Scales an in-memory image to a new size.
//
// Scales image to width x height with a bilinear filter.

void Image_Resize(IMAGE *image, int32_t width, int32_t height);

// Downsamples quantized pixels as D3DX 8's triangle filter does, with
// wrapped edges, rounding directly to the destination's channel depth.
// The result matches D3DX bit for bit, its single-precision sums and
// truncating conversion included.
void Image_DownsampleTriangle(
    IMAGE *image, int32_t width, int32_t height, IMAGE_DEPTH source_depth,
    IMAGE_DEPTH destination_depth);

// Downsamples as Image_DownsampleTriangle does, but converts each filtered
// value to the destination's depth with Image_QuantizeDithered's pattern.
void Image_DownsampleTriangleDithered(
    IMAGE *image, int32_t width, int32_t height, IMAGE_DEPTH source_depth,
    IMAGE_DEPTH destination_depth);
