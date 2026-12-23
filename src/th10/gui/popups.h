#pragma once

#include "th10/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Shows the numbers that rise from where points were scored, in the
// sprites of ascii.anm, for 60 frames each.

#define GUI_POPUP_COUNT 0x2d3
#define GUI_POPUP_DIGITS 10

typedef struct {
    bool active;
    int32_t length; // the digits in glyphs
    // Holds the digits from the ones up, or glyph 10, a dash, for a
    // negative value.
    uint8_t glyphs[GUI_POPUP_DIGITS];
    uint32_t color; // 0xAARRGGBB; the alpha follows the player's distance
    FRAME_TIMER timer;
    VEC3 pos; // in the play area, which rises half a pixel a frame
} GUI_POPUP;

typedef struct {
    GUI_POPUP popups[GUI_POPUP_COUNT];
    // Holds the next popup that Gui_ShowPopup takes. It wraps before the
    // last three, which are never taken.
    int32_t next;
} GUI_POPUPS;

extern const GUI_POPUPS *const g_GuiPopups;

// Clears the popups and adds their update element (priority 15) and draw
// element (priority 35).
RESULT Gui_RegisterPopups(void);

// Removes the elements of the popups.
void Gui_RemovePopups(void);

// Shows value at pos in color, in the next popup.
void Gui_ShowPopup(int32_t value, VEC3 pos, uint32_t color);
