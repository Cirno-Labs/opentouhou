#include "th10/d3dx.h"

#include "stg/sse.h"

#include <stdint.h>

// Returns a * b as d3dx9_31's SSE D3DXMatrixMultiply does: rows 0 and 3
// add the first two products and the last two, then the two sums; rows 1
// and 2 sum the four products from the first on.
static MAT4 M_MatrixMultiply(const MAT4 *const a, const MAT4 *const b)
{
    MAT4 result;
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 4; j++) {
            const float p0 = a->m[i][0] * b->m[0][j];
            const float p1 = a->m[i][1] * b->m[1][j];
            const float p2 = a->m[i][2] * b->m[2][j];
            const float p3 = a->m[i][3] * b->m[3][j];
            if (i == 0 || i == 3) {
                result.m[i][j] = (p0 + p1) + (p2 + p3);
            } else {
                result.m[i][j] = p0 + p1 + p2 + p3;
            }
        }
    }
    return result;
}

VEC3 D3dx_Vec3Project(
    const VEC3 v, const GFX_VIEW *const view, const MAT4 *const world)
{
    const MAT4 world_view = M_MatrixMultiply(world, &view->view);
    const MAT4 m = M_MatrixMultiply(&world_view, &view->projection);
    const VEC3 clip = Sse_Vec3TransformCoord(v, &m);
    const VIEWPORT *const viewport = &view->viewport;
    return (VEC3) {
        (clip.x + 1.0f) * viewport->width * 0.5f + viewport->x,
        (1.0f - clip.y) * viewport->height * 0.5f + viewport->y,
        (viewport->max_z - viewport->min_z) * clip.z + viewport->min_z,
    };
}
