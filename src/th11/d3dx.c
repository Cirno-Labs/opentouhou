#include "th11/d3dx.h"

#include "stg/sse.h"

#include <stdint.h>

MAT4 D3dx_MatrixMultiply(const MAT4 *const a, const MAT4 *const b)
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
    const MAT4 world_view = D3dx_MatrixMultiply(world, &view->view);
    const MAT4 m = D3dx_MatrixMultiply(&world_view, &view->projection);
    const VEC3 clip = Sse_Vec3TransformCoord(v, &m);
    const VIEWPORT *const viewport = &view->viewport;
    return (VEC3) {
        (clip.x + 1.0f) * 0.5f * viewport->width + viewport->x,
        (1.0f - clip.y) * 0.5f * viewport->height + viewport->y,
        (viewport->max_z - viewport->min_z) * clip.z + viewport->min_z,
    };
}

VEC3 D3dx_Vec3Normalize(const VEC3 v)
{
    const float squared = v.x * v.x + v.y * v.y + v.z * v.z;
    if (!(squared >= 0x1p-46f)) {
        return (VEC3) {};
    }
    return Sse_Vec3Normalize(v);
}

MAT4 D3dx_MatrixLookAtLH(const VEC3 eye, const VEC3 at, const VEC3 up)
{
    const VEC3 z = D3dx_Vec3Normalize(Vec3_Sub(at, eye));
    const VEC3 x = D3dx_Vec3Normalize(Vec3_Cross(up, z));
    const VEC3 y = Vec3_Cross(z, x);
    MAT4 m = Mat4_Identity();
    m.m[0][0] = x.x;
    m.m[1][0] = x.y;
    m.m[2][0] = x.z;
    m.m[0][1] = y.x;
    m.m[1][1] = y.y;
    m.m[2][1] = y.z;
    m.m[0][2] = z.x;
    m.m[1][2] = z.y;
    m.m[2][2] = z.z;
    m.m[3][0] = -Vec3_Dot(x, eye);
    m.m[3][1] = -Vec3_Dot(y, eye);
    m.m[3][2] = -Vec3_Dot(z, eye);
    return m;
}

VEC4 D3dx_Vec3Transform(const VEC3 v, const MAT4 *const matrix)
{
    const float xy[4] = {
        v.x * matrix->m[0][0] + v.y * matrix->m[1][0],
        v.x * matrix->m[0][1] + v.y * matrix->m[1][1],
        v.x * matrix->m[0][2] + v.y * matrix->m[1][2],
        v.x * matrix->m[0][3] + v.y * matrix->m[1][3],
    };
    return (VEC4) {
        xy[0] + (v.z * matrix->m[2][0] + matrix->m[3][0]),
        xy[1] + (v.z * matrix->m[2][1] + matrix->m[3][1]),
        xy[2] + (v.z * matrix->m[2][2] + matrix->m[3][2]),
        xy[3] + (v.z * matrix->m[2][3] + matrix->m[3][3]),
    };
}
