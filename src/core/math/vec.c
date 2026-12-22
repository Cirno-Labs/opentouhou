#include "core/math/vec.h"

#include "core/base/types.h"
#include "core/math/x87.h"

VEC3 Vec3_Add(const VEC3 a, const VEC3 b)
{
    return (VEC3) { a.x + b.x, a.y + b.y, a.z + b.z };
}

VEC3 Vec3_Sub(const VEC3 a, const VEC3 b)
{
    return (VEC3) { a.x - b.x, a.y - b.y, a.z - b.z };
}

VEC3 Vec3_Scale(const VEC3 v, const float s)
{
    return (VEC3) { v.x * s, v.y * s, v.z * s };
}

float Vec3_Dot(const VEC3 a, const VEC3 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

float Vec3_Length(const VEC3 v)
{
    return X87_Sqrt(Vec3_Dot(v, v));
}

VEC3 Vec3_Normalize(const VEC3 v)
{
    const float squared = Vec3_Dot(v, v);
    const float near_one = squared - 1.0f;
    if (near_one >= -1e-5f && near_one <= 1e-5f) {
        return v;
    }
    if (squared <= 1e-10f) {
        return (VEC3) {};
    }
    return Vec3_Scale(v, 1.0f / X87_Sqrt(squared));
}

VEC3 Vec3_Cross(const VEC3 a, const VEC3 b)
{
    return (VEC3) {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}
