#pragma once

// Vectors and the subset of D3DX8's vector maths that the games call
// (D3DXVec3Normalize and the pieces it builds on). Built on core/math/x87
// for sqrt, so these reproduce the x87 at 24-bit precision too.
//
// Operation order within each function follows the formulas in the D3DX8
// documentation (Wine's d3dx8/d3dx9 maths is a readable reference for
// those formulas, under LGPL-2.1-or-later; the code here is written from
// the documented formulas, not from Wine's). Native D3DX8's exact
// operation order is NOT yet verified against the real DLL: D3DX8 also
// picks CPU-specific code paths at runtime (for example, an SSE
// reciprocal-square-root approximation inside D3DXVec3Normalize), which
// this does not reproduce. Functions below whose order is a guess say so;
// replay traces will settle it later.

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

// Returns v scaled by 1 / Vec3_Length(v). The result is unspecified for a
// zero vector, as D3DXVec3Normalize's is.
VEC3 Vec3_Normalize(VEC3 v);

// Returns the cross product a x b, as D3DXVec3Cross does.
VEC3 Vec3_Cross(VEC3 a, VEC3 b);
