#include "core/math/mat4.h"

#include "core/base/types.h"
#include "core/math/x87.h"

VEC3 Mat4_TransformCoord(const VEC3 v, const MAT4 *const m)
{
    const float x =
        v.x * m->m[0][0] + v.y * m->m[1][0] + v.z * m->m[2][0] + m->m[3][0];
    const float y =
        v.x * m->m[0][1] + v.y * m->m[1][1] + v.z * m->m[2][1] + m->m[3][1];
    const float z =
        v.x * m->m[0][2] + v.y * m->m[1][2] + v.z * m->m[2][2] + m->m[3][2];
    const float w =
        v.x * m->m[0][3] + v.y * m->m[1][3] + v.z * m->m[2][3] + m->m[3][3];
    const float near_one = w - 1.0f;
    if (near_one >= -1e-5f && near_one <= 1e-5f) {
        return (VEC3) { x, y, z };
    }
    const float inverse = 1.0f / w;
    return (VEC3) { x * inverse, y * inverse, z * inverse };
}

VEC3 Mat4_Project(
    const VEC3 v, const VIEWPORT *const viewport, const MAT4 *const projection,
    const MAT4 *const view, const MAT4 *const world)
{
    MAT4 m = Mat4_Multiply(world, view);
    m = Mat4_Multiply(&m, projection);
    const VEC3 clip = Mat4_TransformCoord(v, &m);
    return (VEC3) {
        viewport->x + (1.0f + clip.x) * viewport->width / 2.0f,
        viewport->y + (1.0f - clip.y) * viewport->height / 2.0f,
        viewport->min_z + clip.z * (viewport->max_z - viewport->min_z),
    };
}

MAT4 Mat4_Identity(void)
{
    MAT4 m = { 0 };
    m.m[0][0] = 1.0f;
    m.m[1][1] = 1.0f;
    m.m[2][2] = 1.0f;
    m.m[3][3] = 1.0f;
    return m;
}

MAT4 Mat4_Multiply(const MAT4 *const a, const MAT4 *const b)
{
    MAT4 result;
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 4; j++) {
            const float p0 = a->m[i][0] * b->m[0][j];
            const float p1 = a->m[i][1] * b->m[1][j];
            const float p2 = a->m[i][2] * b->m[2][j];
            const float p3 = a->m[i][3] * b->m[3][j];
            result.m[i][j] = (p0 + p2) + (p1 + p3);
        }
    }
    return result;
}

MAT4 Mat4_RotationQuaternion(const VEC4 q)
{
    // D3DX8 doubles x, y and z first, then takes each diagonal entry from
    // one as two subtractions.
    const float x2 = q.x * 2.0f;
    const float y2 = q.y * 2.0f;
    const float z2 = q.z * 2.0f;
    const float xx = x2 * q.x;
    const float xy = y2 * q.x;
    const float xz = z2 * q.x;
    const float yy = y2 * q.y;
    const float yz = z2 * q.y;
    const float zz = z2 * q.z;
    const float wx = x2 * q.w;
    const float wy = y2 * q.w;
    const float wz = z2 * q.w;
    MAT4 m = Mat4_Identity();
    m.m[0][0] = 1.0f - yy - zz;
    m.m[0][1] = xy + wz;
    m.m[0][2] = xz - wy;
    m.m[1][0] = xy - wz;
    m.m[1][1] = 1.0f - xx - zz;
    m.m[1][2] = yz + wx;
    m.m[2][0] = xz + wy;
    m.m[2][1] = yz - wx;
    m.m[2][2] = 1.0f - xx - yy;
    return m;
}

MAT4 Mat4_LookAtLH(const VEC3 eye, const VEC3 at, const VEC3 up)
{
    const VEC3 z_axis = Vec3_Normalize(Vec3_Sub(at, eye));
    const VEC3 x_axis = Vec3_Normalize(Vec3_Cross(up, z_axis));
    const VEC3 y_axis = Vec3_Cross(z_axis, x_axis);

    MAT4 m = Mat4_Identity();
    m.m[0][0] = x_axis.x;
    m.m[1][0] = x_axis.y;
    m.m[2][0] = x_axis.z;
    m.m[0][1] = y_axis.x;
    m.m[1][1] = y_axis.y;
    m.m[2][1] = y_axis.z;
    m.m[0][2] = z_axis.x;
    m.m[1][2] = z_axis.y;
    m.m[2][2] = z_axis.z;
    m.m[3][0] = -Vec3_Dot(x_axis, eye);
    m.m[3][1] = -Vec3_Dot(y_axis, eye);
    m.m[3][2] = -Vec3_Dot(z_axis, eye);
    return m;
}

MAT4 Mat4_PerspectiveFovLH(
    const float fov_y, const float aspect, const float near_z,
    const float far_z)
{
    float sine = 0.0f;
    float cosine = 0.0f;
    X87_SinCos(fov_y * 0.5f, &sine, &cosine);
    const float y_scale = cosine / sine;
    const float x_scale = y_scale / aspect;
    const float z_scale = far_z / (far_z - near_z);

    MAT4 m = { 0 };
    m.m[0][0] = x_scale;
    m.m[1][1] = y_scale;
    m.m[2][2] = z_scale;
    m.m[3][2] = -(z_scale * near_z);
    m.m[2][3] = 1.0f;
    return m;
}
