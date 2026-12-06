#pragma once

// The presenter shows a frame: the graphics page through the 16-color
// palette, with text RAM on top in its fixed digital colors.

#include "core/base/result.h"

RESULT Present_Init(void);
void Present_Shutdown(void);

// Draws the frame's graphics, then its text in fixed digital colors.
void Present_Draw(void);
