#pragma once

#include "th09/scene.h"

// Runs the options and the key config of the two sides, pushed over the
// title.

// The key config edits the gamepad and joystick bindings of the side it
// shows, P1's or P2's, and leaves the keyboard's. Each button row shows one
// pad button of its action as a number, and a press of a pad button gives
// it to the row at the cursor; every other row of the side that had it
// takes the row's old button. Leaving the key config asks the SDL host for
// the changed bindings of both sides. The device row keeps the original's
// choice and dims the button rows for a keyboard, but the host's bindings,
// not the row, decide which devices feed a side. The window and color rows
// of the options change the SDL host's window mode and the screen's color
// depth as the options close.
extern const SCENE_STRATEGY g_SceneOptions;

// Shows the options under the title menu as the title's Option entry is
// chosen, 30 calcs before the title opens them: the original's options run
// their first calc at once, and the title then shows their choices.
void Options_Preview(void);
