#pragma once

#include "th04/scene.h"

// The first-run sound setup: starts with FM86 and FM effects selected,
// whatever the stored options say, and samples release and press on
// opposite sides of one counted wait. Commits each mode to the session
// and the settings when its choice window closes, then closes after the
// final fade.
extern const SCENE_STRATEGY g_SceneSetup;
