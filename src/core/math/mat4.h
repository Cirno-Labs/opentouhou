#pragma once

#include "core/math/vec.h"

// Matrices and the subset of D3DX8's matrix maths that the games call
// (D3DXMatrixLookAtLH, D3DXMatrixPerspectiveFovLH, D3DXVec3Project), built
// like core/math/vec.h, with the same caveats, and on core/math/x87 for tan.

// Row-major, row-vector, like D3D: a point transforms as v * m, and
// Mat4_Multiply(a, b) composes them so that v * Mat4_Multiply(a, b) ==
// (v * a) * b, the same order D3DXMatrixMultiply uses.
typedef struct {
    float m[4][4];
} MAT4;

// A D3DVIEWPORT8 (x, y, width, height in pixels; min_z and max_z the depth
// range, usually 0 and 1).
typedef struct {
    float x;
    float y;
    float width;
    float height;
    float min_z;
    float max_z;
} VIEWPORT;

// Transforms v as a point (w = 1) by m and divides by the transformed w,
// as D3DXVec3TransformCoord does on x87: each coordinate sums its terms in
// order, then is multiplied by 1 / w, unless w is within 1e-5 of 1.
VEC3 Mat4_TransformCoord(VEC3 v, const MAT4 *m);

// Transforms v by world, then view, then projection (D3DXMatrixMultiply
// composes the three in that order into one matrix, then
// Mat4_TransformCoord applies it), and maps the result from clip space
// into the viewport: x and y from [-1, 1] to [viewport.x, viewport.x +
// viewport.width] (and the y equivalent, flipped as D3D's viewport is),
// and z from [0, 1] to [viewport.min_z, viewport.max_z]. This is what
// D3DXVec3Project does.
VEC3 Mat4_Project(
    VEC3 v, const VIEWPORT *viewport, const MAT4 *projection, const MAT4 *view,
    const MAT4 *world);

MAT4 Mat4_Identity(void);

// Returns a * b, so that a point transforms the same through the result
// as through a and then b: v * Mat4_Multiply(a, b) == (v * a) * b. Each
// element sums its four products as D3DXMatrixMultiply does on x87: the
// first and third, the second and fourth, then the two sums.
MAT4 Mat4_Multiply(const MAT4 *a, const MAT4 *b);

// Builds the rotation matrix of the unit quaternion q (x, y, z the
// vector part, w the scalar), in D3DXMatrixRotationQuaternion's
// operation order.
MAT4 Mat4_RotationQuaternion(VEC4 q);

// Builds a left-handed view matrix looking from eye toward at, with up
// giving the camera's up direction, as D3DXMatrixLookAtLH does.
MAT4 Mat4_LookAtLH(VEC3 eye, VEC3 at, VEC3 up);

// Builds a left-handed perspective projection matrix, as
// D3DXMatrixPerspectiveFovLH does: fov_y is the vertical field of view in
// radians, aspect is width / height, and near_z and far_z are the depth
// clip planes. It rounds as D3DX8 does at 24-bit precision: the scale is
// the cosine over the sine of half fov_y, and the depth offset is near_z
// times the depth scale, negated.
MAT4 Mat4_PerspectiveFovLH(
    float fov_y, float aspect, float near_z, float far_z);
