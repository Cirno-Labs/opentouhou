#pragma once

#include "th11/gui/state.h"

// Runs the stage dialogue of the gameplay interface: its portraits, text
// lines and the GUI_EVENT_* events of its instructions.

// Starts script index of gui's dialogue file and makes index + 1 the
// hints' base. Reports failure for an index outside the file or when the
// text animation is not loaded.
RESULT Gui_BeginMsg(GUI *gui, int32_t index);

// Removes the dialogue's sprites and stops its script.
void Gui_EndMsg(GUI *gui);

// Runs the instructions of the dialogue that are due this frame. Returns
// true once the script ends. A wait keeps the script at its instruction.
bool Gui_RunMsg(GUI *gui);
