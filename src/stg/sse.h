#pragma once

#include "core/math/mat4.h"
#include "core/math/vec.h"

// Reproduces the SSE code path of the D3DX8 maths that th08 and th09
// link statically and pick on a CPU with SSE. Its normalize differs from
// core/math/vec's exact one in the last bits, which replays see.

// Returns 1 / sqrt(x) as an Intel CPU's rsqrtss approximates it, to 12
// bits, bit for bit for every x, zero, infinity and NaN included.
float Sse_Rsqrt(float x);

// Returns v scaled to unit length as D3DXVec3Normalize does on SSE: one
// Newton step refines Sse_Rsqrt of the squared length. A vector whose
// squared length is below 2^-46 comes back as zero.
VEC3 Sse_Vec3Normalize(VEC3 v);

// Returns 1 / x as rcpss approximates it, to 12 bits. On x86 it is the
// CPU's own rcpss, whose bits differ between vendors: the original's are
// Intel's. Other targets get the exact quotient, which the Newton step of
// Sse_Vec3TransformCoord brings to within an ulp or so of Intel's.
float Sse_Rcp(float x);

// Returns sin(angle) and cos(angle) as D3DXMatrixRotationX and
// D3DXMatrixRotationY compute them on SSE2: angle reduced by pi/2 in four
// parts, then polynomials in float. Either can be an ulp off the rounded
// value. D3DXMatrixRotationZ uses fsincos (X87_SinCos) instead.
void Sse_SinCos(float angle, float *sine, float *cosine);

// Returns a * b as D3DXMatrixMultiply does on SSE: each element sums its
// four products from the first on, so that a sum of negative zeros stays
// negative.
MAT4 Sse_MatrixMultiply(const MAT4 *a, const MAT4 *b);

// Returns the view from eye towards at with up as D3DXMatrixLookAtLH
// does on SSE: Mat4_LookAtLH with its axes normalized through
// Sse_Vec3Normalize.
MAT4 Sse_MatrixLookAtLH(VEC3 eye, VEC3 at, VEC3 up);

// Transforms v as a point by m as D3DXVec3TransformCoord does on SSE: x
// and y's terms summed, then z's term and the translation, then the two
// sums added, and divided by w through one Newton step on Sse_Rcp.
VEC3 Sse_Vec3TransformCoord(VEC3 v, const MAT4 *m);

// Projects v through world, view and projection onto viewport as
// D3DXVec3Project does with the SSE maths: Mat4_Project, with the
// functions above in place of the exact ones.
VEC3 Sse_Vec3Project(
    VEC3 v, const VIEWPORT *viewport, const MAT4 *projection, const MAT4 *view,
    const MAT4 *world);
