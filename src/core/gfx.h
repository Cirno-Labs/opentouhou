#pragma once

// Renders the games' graphics: textures, sprites and the output window,
// hiding the GPU backend behind draw.h and output.h. backend.h, which games
// do not include, is the interface a backend or a test's fake implements.

#include "core/gfx/draw.h"
#include "core/gfx/output.h"
#include "core/gfx/texture.h"
#include "core/gfx/types.h"
