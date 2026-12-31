#pragma once

#include "th11/gui/state.h"

// Draws the owning GUI's front and overlay passes.
// Keeps its native tracked-caption mutation in the drawing pass.

void Gui_Draw(GUI *gui);
void Gui_DrawFront(GUI *gui);
