#pragma once

#include "core/math/vec.h"

// Builds matrices and does the subset of D3DX8's matrix maths that the
// games call, built like core/math/vec.h, with the same caveats, and on
// core/math/x87 for tan.

// Holds a row-major matrix for row vectors, as D3D does: a point
// transforms as v * m.
typedef struct {
    float m[4][4];
} MAT4;

// Holds a D3DVIEWPORT8.
typedef struct {
    // The left edge, in pixels.
    float x;

    // The top edge, in pixels.
    float y;

    // The width, in pixels.
    float width;

    // The height, in pixels.
    float height;

    // The low end of the depth range, usually 0.
    float min_z;

    // The high end of the depth range, usually 1.
    float max_z;
} VIEWPORT;

// Transforms v as a point (w = 1) by m and divides by the transformed w,
// as D3DXVec3TransformCoord does on x87.
VEC3 Mat4_TransformCoord(VEC3 v, const MAT4 *m);

// Transforms v by world, then view, then projection, and maps the result
// from clip space into the viewport, as D3DXVec3Project does.
VEC3 Mat4_Project(
    VEC3 v, const VIEWPORT *viewport, const MAT4 *projection, const MAT4 *view,
    const MAT4 *world);

MAT4 Mat4_Identity(void);

// Returns a * b, so that v * Mat4_Multiply(a, b) == (v * a) * b, summed as
// D3DXMatrixMultiply sums on x87.
MAT4 Mat4_Multiply(const MAT4 *a, const MAT4 *b);

// Builds the rotation matrix of the unit quaternion q, w being the scalar
// part, as D3DXMatrixRotationQuaternion does.
MAT4 Mat4_RotationQuaternion(VEC4 q);

// Builds a left-handed view matrix looking from eye toward at, with up
// giving the camera's up direction, as D3DXMatrixLookAtLH does.
MAT4 Mat4_LookAtLH(VEC3 eye, VEC3 at, VEC3 up);

// Builds a left-handed perspective projection matrix, as
// D3DXMatrixPerspectiveFovLH does at 24-bit precision. fov_y is the
// vertical field of view in radians, and aspect is width / height.
MAT4 Mat4_PerspectiveFovLH(
    float fov_y, float aspect, float near_z, float far_z);
