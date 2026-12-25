#pragma once

#include "core/math/mat4.h"
#include "core/math/vec.h"

// Reproduces the SSE code path of the D3DX8 maths that th08 and th09 link.
// Its normalize differs from core/math/vec's in the last bits, which
// replays see.

// Returns 1 / sqrt(x) as Intel's rsqrtss approximates it to 12 bits, bit
// for bit, special values included.
float Sse_Rsqrt(float x);

// Returns v scaled to unit length as D3DXVec3Normalize does on SSE. A
// vector whose squared length is below 2^-46 comes back as zero.
VEC3 Sse_Vec3Normalize(VEC3 v);

// Returns 1 / x as rcpss approximates it. On x86 it is the CPU's own
// rcpss, whose bits differ between vendors. Other targets get the exact
// quotient.
float Sse_Rcp(float x);

// Returns sin and cos of angle as D3DXMatrixRotationX and
// D3DXMatrixRotationY compute them on SSE2. Either can be an ulp off.
void Sse_SinCos(float angle, float *sine, float *cosine);

// Returns a * b as D3DXMatrixMultiply does on SSE.
MAT4 Sse_MatrixMultiply(const MAT4 *a, const MAT4 *b);

// Returns the view from eye towards at, as D3DXMatrixLookAtLH does on SSE.
MAT4 Sse_MatrixLookAtLH(VEC3 eye, VEC3 at, VEC3 up);

// Transforms v as a point by m as D3DXVec3TransformCoord does on SSE.
VEC3 Sse_Vec3TransformCoord(VEC3 v, const MAT4 *m);

// Projects v onto the viewport, as D3DXVec3Project does on SSE.
VEC3 Sse_Vec3Project(
    VEC3 v, const VIEWPORT *viewport, const MAT4 *projection, const MAT4 *view,
    const MAT4 *world);
