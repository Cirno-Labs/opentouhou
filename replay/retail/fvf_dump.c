#include "replay/retail/fvf_dump.h"

#include "replay/harness/draw_dump.h"

#include <stddef.h>
#include <string.h>

// The D3DPT_* primitive types.
enum {
    M_POINT_LIST = 1,
    M_LINE_LIST = 2,
    M_LINE_STRIP = 3,
    M_TRIANGLE_LIST = 4,
    M_TRIANGLE_STRIP = 5,
    M_TRIANGLE_FAN = 6,
};

// The D3DFVF_* flags and masks, and the sizes of the vertex members that
// they lay out in this order: position, diffuse, specular, texture
// coordinates.
#define M_FVF_POSITION_MASK 0x00eu
#define M_FVF_XYZRHW 0x004u
#define M_FVF_DIFFUSE 0x040u
#define M_FVF_SPECULAR 0x080u
#define M_FVF_TEXCOUNT_MASK 0xf00u
#define M_XYZ_SIZE (3 * sizeof(float))
#define M_XYZRHW_SIZE (4 * sizeof(float))
#define M_COLOR_SIZE sizeof(uint32_t)

uint32_t FvfDump_VertexCount(const uint32_t type, const uint32_t count)
{
    switch (type) {
    case M_POINT_LIST:
        return count;
    case M_LINE_LIST:
        return count * 2;
    case M_LINE_STRIP:
        return count + 1;
    case M_TRIANGLE_LIST:
        return count * 3;
    case M_TRIANGLE_STRIP:
    case M_TRIANGLE_FAN:
        return count + 2;
    default:
        return 0;
    }
}

void FvfDump_Draw(
    FILE *const file, const int32_t index, const FVF_DUMP_STATE *const state,
    const uint32_t type, const uint32_t count, const void *const data,
    const uint32_t stride)
{
    const uint32_t fvf = state->fvf;
    const bool pretransformed = (fvf & M_FVF_POSITION_MASK) == M_FVF_XYZRHW;
    DrawDump_Draw(
        file, index, pretransformed, state->world, state->view,
        state->projection);
    DrawDump_Stage(
        file, state->factor, state->color[0], state->color[1], state->color[2],
        state->alpha[0], state->alpha[1], state->alpha[2]);
    if (data == nullptr) {
        return;
    }
    const size_t color_offset = pretransformed ? M_XYZRHW_SIZE : M_XYZ_SIZE;
    const bool diffuse = (fvf & M_FVF_DIFFUSE) != 0;
    size_t uv_offset = color_offset;
    if (diffuse) {
        uv_offset += M_COLOR_SIZE;
    }
    if ((fvf & M_FVF_SPECULAR) != 0) {
        uv_offset += M_COLOR_SIZE;
    }
    const bool textured = (fvf & M_FVF_TEXCOUNT_MASK) != 0;
    const uint32_t vertices = FvfDump_VertexCount(type, count);
    for (uint32_t i = 0; i < vertices; i++) {
        const uint8_t *const vertex =
            (const uint8_t *)data + (size_t)i * stride;
        float xyz[3] = {};
        float uv[2] = {};
        uint32_t color = 0xffffffffu;
        memcpy(xyz, vertex, sizeof(xyz));
        if (diffuse) {
            memcpy(&color, vertex + color_offset, sizeof(color));
        }
        if (textured) {
            memcpy(uv, vertex + uv_offset, sizeof(uv));
        }
        if (textured && !pretransformed && state->texture != nullptr) {
            // Two coordinates take the third row as their translation;
            // the screen shows pretransformed vertices untransformed.
            const float *const m = state->texture;
            const float u = uv[0];
            const float v = uv[1];
            uv[0] = u * m[0] + v * m[4] + m[8];
            uv[1] = u * m[1] + v * m[5] + m[9];
        }
        DrawDump_Vertex(file, xyz[0], xyz[1], xyz[2], uv[0], uv[1], color);
    }
}
