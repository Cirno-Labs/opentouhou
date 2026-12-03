#pragma once

#include "core/base/result.h"
#include "stg/chain.h"

// Draws the interface of a frame: the HUD, the banners and the dialogue.
CHAIN_STATUS Gui_Draw(void);

// Adds the draw element of the interface (priority 12), which runs
// Gui_Draw. g_Gui must be set up by Gui_Register first.
RESULT Gui_RegisterDraw(void);

// Removes the draw element.
void Gui_RemoveDraw(void);
