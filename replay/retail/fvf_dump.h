#pragma once

#include <stdint.h>
#include <stdio.h>

// Writes Direct3D 8 and 9 draws of flexible-vertex-format vertices as
// replay/harness/draw_dump.h does. Takes the D3DFVF_*, D3DPT_*, D3DTOP_* and
// D3DTA_* values, which the two versions share.

// Holds the state of a draw: its vertex format; its world, view and
// projection, 4 x 4 matrices row by row; the first texture stage's
// transform, or nullptr when the stage transforms no coordinates; and the
// texture factor and the operation and two arguments of the first texture
// stage's color and alpha.
typedef struct {
    uint32_t fvf;
    const float *world;
    const float *view;
    const float *projection;
    const float *texture;
    uint32_t factor;
    uint32_t color[3];
    uint32_t alpha[3];
} FVF_DUMP_STATE;

// Returns how many vertices count primitives of type take, or 0 for a type
// other than the D3DPT_* lists, strips and fans.
uint32_t FvfDump_VertexCount(uint32_t type, uint32_t count);

// Writes draw index of count primitives of type with state, then the
// vertices of data, stride bytes apart, when it is not nullptr: their
// positions, diffuse colors and first texture coordinates, those through
// the texture transform when the state has one and they are not
// pretransformed.
void FvfDump_Draw(
    FILE *file, int32_t index, const FVF_DUMP_STATE *state, uint32_t type,
    uint32_t count, const void *data, uint32_t stride);
