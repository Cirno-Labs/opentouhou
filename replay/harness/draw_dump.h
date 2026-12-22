#pragma once

#include <stdint.h>
#include <stdio.h>

// Writes the draws of one frame as text, a block per draw, so that the
// dumps of a port and of its original diff draw by draw. Each float is
// written as its bits in hex.

// Starts draw index: whether its positions are pre-transformed, and its
// 4 x 4 matrices, row by row. world is nullptr for a draw without one.
void DrawDump_Draw(
    FILE *file, int32_t index, bool pretransformed, const float *world,
    const float *view, const float *projection);

// Writes the texture factor of the draw last started as ARGB, and the
// operation and two arguments of its first texture stage's color and
// alpha, as the device's enum values.
void DrawDump_Stage(
    FILE *file, uint32_t factor, uint32_t color_op, uint32_t color_arg1,
    uint32_t color_arg2, uint32_t alpha_op, uint32_t alpha_arg1,
    uint32_t alpha_arg2);

// Writes a vertex of the draw last started, its diffuse color as ARGB.
void DrawDump_Vertex(
    FILE *file, float x, float y, float z, float u, float v, uint32_t color);
