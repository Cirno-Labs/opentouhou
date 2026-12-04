#pragma once

#include "th07/scene.h"

// Runs the options and the pad button configuration pushed over the
// title.
//
// The pad button configuration edits the gamepad and joystick bindings of
// shell/game and leaves the keyboard's. Each row shows one pad button of
// its action as a number, and a press of a pad button gives it to the row
// at the cursor; every other row that had it takes the row's old button.
// The d-pad, the sticks and the hats only move the cursor. Leaving the
// screen asks shell/game for the changed bindings. The window row of the
// options shows and changes shell/game's window mode, which changes when
// the options close. The color depth row shows no choice and ignores
// changes (see th07/settings.h).
extern const SCENE_STRATEGY g_SceneOptions;
