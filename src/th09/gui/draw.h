#pragma once

#include "th09/side.h"

#include "core/base/result.h"

// Draws the interface: the shared element draws the frame, the outlines,
// the dialogue, the round's end and its bonus; each side's element draws
// its HUD over its play area and the wipe between rounds.

// Adds the shared draw element (priority 0x1c). Gui_Register must have
// set up g_Gui first.
RESULT Gui_RegisterDraw(void);

void Gui_RemoveDraw(void);

// Adds side's draw element (priority 0x1a + side).
RESULT Gui_RegisterSideDraw(SIDE_ID side);

void Gui_RemoveSideDraw(SIDE_ID side);
