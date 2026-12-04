#pragma once

#include "core/input.h"

// Gives a game no input and the windowed mode, and ignores every request
// but binding ones, standing in for shell/game where a game runs without
// it.

// Gives the game's input schema, or nullptr to drop it. Shell_GetDeviceInput
// writes zeroed input of its size; Shell_GetBindings returns player 1's
// bindings, which start at the schema's defaults. Bind, unbind and pad-reset
// requests queue as in shell/game and take effect at NullShell_EndTick.
void NullShell_SetInputSchema(const INPUT_SCHEMA *schema);

// Applies the queued binding requests; the harness calls it after each tick.
void NullShell_EndTick(void);
