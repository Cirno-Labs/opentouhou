#pragma once

// The presenter shows a frame: the graphics page through the 16-color
// palette, with text RAM on top in its fixed digital colors.

#include "th02/display/text.h"
#include "th02/display/video.h"

RESULT Present_Init(void);
void Present_Shutdown(void);

// Draws the frame's graphics, then its text in fixed digital colors.
void Present_Draw(
    bool text_visible, const GAIJI *gaiji, const FONTS_TRAM_LOADER *font,
    uint16_t first_cell, bool blink_visible);
