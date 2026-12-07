#pragma once

// Presents a PC-98 frame: the graphics layer under the digital text layer,
// without changing game state, page storage, palettes or blink phase.

#include "core/base/result.h"
#include "core/gfx/types.h"

#define PRESENT_WIDTH 640
#define PRESENT_HEIGHT 400

// Writes the displayed layer as PRESENT_WIDTH x PRESENT_HEIGHT palette
// indices, stride bytes apart. Text indices are 0 for transparent, then
// black, blue, red, magenta, green, cyan, yellow and white.
typedef void (*PRESENT_SCANOUT)(uint8_t *pixels, size_t stride);

// Writes the displayed graphics like PRESENT_SCANOUT, and the 16-color
// palette that their indices pick from.
typedef void (*PRESENT_GRAPHICS)(
    uint8_t *pixels, size_t stride, GFX_COLOR palette[16]);

RESULT Present_Init(void);
void Present_Shutdown(void);

// Draws the graphics layer through its palette, then the text layer over
// it unless text is nullptr.
void Present_Draw(PRESENT_GRAPHICS graphics, PRESENT_SCANOUT text);
