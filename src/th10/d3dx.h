#pragma once

// Reproduces the d3dx9_31 maths that the original calls, as that
// library's CPU dispatch runs it on an SSE machine.

#include "core/gfx.h"
#include "core/math/mat4.h"
#include "core/math/vec.h"

// Projects v through world and view's matrices onto its viewport as
// D3DXVec3Project does: the two matrix products in d3dx9_31's sum order
// (rows 0 and 3 add their products in pairs, rows 1 and 2 from the first
// on), Sse_Vec3TransformCoord, then the viewport. Bit for bit only with
// the x87 control word at 24-bit precision, as th10's device leaves it.
VEC3 D3dx_Vec3Project(VEC3 v, const GFX_VIEW *view, const MAT4 *world);
