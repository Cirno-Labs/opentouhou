#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/gfx/types.h"
#include "core/image.h"

// Starts and stops the renderer on the program's window, and reads back
// what it drew.

typedef struct SDL_Window SDL_Window;

// Starts the renderer on the program's window, with a logical screen of
// width x height. Without Gfx_Init, every gfx call draws nothing and
// textures keep only their size.
RESULT Gfx_Init(SDL_Window *window, int32_t width, int32_t height);
void Gfx_Shutdown(void);

// Read back the logical screen of the last tick, or the last presented
// window, as top-down RGBA.
RESULT Gfx_ReadScreen(const ALLOCATOR *allocator, IMAGE *out);
RESULT Gfx_ReadOutput(const ALLOCATOR *allocator, IMAGE *out);

// Reads back the logical screen as Gfx_ReadScreen does into image,
// keeping its pixels when image already has the screen's size, else
// freeing them and creating image from allocator. image starts empty or
// from an earlier read. Leaves image empty on failure.
RESULT Gfx_ReadScreenInto(const ALLOCATOR *allocator, IMAGE *image);

// Reads back source of the logical screen as drawn so far in this tick,
// as top-down RGBA. A source outside the screen, or a renderer that is not
// started, is a failure.
RESULT Gfx_ReadScreenRect(
    GFX_RECT source, const ALLOCATOR *allocator, IMAGE *out);
