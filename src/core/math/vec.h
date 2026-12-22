#pragma once

// Vectors and the subset of D3DX8's vector maths that the games call, on
// core/math/x87 and in the operation order of the D3DX8 documentation (not
// Wine's code, unverified against the DLL); a guessed order says so.

typedef struct {
    float x;
    float y;
} VEC2;

typedef struct {
    float x;
    float y;
    float z;
} VEC3;

typedef struct {
    float x;
    float y;
    float z;
    float w;
} VEC4;

VEC3 Vec3_Add(VEC3 a, VEC3 b);
VEC3 Vec3_Sub(VEC3 a, VEC3 b);
VEC3 Vec3_Scale(VEC3 v, float s);
float Vec3_Dot(VEC3 a, VEC3 b);

// Returns sqrt(Vec3_Dot(v, v)), as D3DXVec3Length does.
float Vec3_Length(VEC3 v);

// Returns v scaled by 1 / Vec3_Length(v), as D3DX8's x87 code does: v
// itself when its squared length is within 1e-5 of 1, and zero when that
// is 1e-10 or less. The SSE paths are stg/sse's.
VEC3 Vec3_Normalize(VEC3 v);

// Returns the cross product a x b, as D3DXVec3Cross does.
VEC3 Vec3_Cross(VEC3 a, VEC3 b);
