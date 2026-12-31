#pragma once

#include "th11/gui/state.h"

// Runs the owning GUI's decoded dialogue and its animation lifetimes.
// Publishes gameplay actions synchronously at the original call sites.

RESULT Gui_BeginMsg(GUI *gui, int32_t index);
void Gui_EndMsg(GUI *gui);

// Returns true at END; waits leave PC and the instruction clock unchanged.
bool Gui_RunMsg(GUI *gui);
