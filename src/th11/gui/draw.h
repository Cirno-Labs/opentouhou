#pragma once

#include "th11/gui/state.h"

// Draws the panel of the gameplay interface, its boss bar and its captions.

// Draws gui's gauges, values and boss bar. Draws the spell time and clear
// bonus captions, and removes the spell time caption once the spell has
// ended.
void Gui_Draw(GUI *gui);

// Draws gui's lives and the boss marker, in front of the play area.
void Gui_DrawFront(GUI *gui);
