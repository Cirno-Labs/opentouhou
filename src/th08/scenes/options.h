#pragma once

#include "th08/scene.h"

// Runs the options and the pad button configuration pushed over the
// title.

// The pad button configuration edits the gamepad and joystick bindings of
// the SDL host and leaves the keyboard's; leaving it asks the SDL host
// for the changed bindings.
extern const SCENE_STRATEGY g_SceneOptions;
