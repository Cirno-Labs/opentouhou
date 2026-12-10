#pragma once

#include "th05/scene.h"

// The first-run sound setup: starts with FM86 and FM effects selected,
// whatever the stored options say. Unlike th04's, it senses the release
// at once on each tick and the press after each VSync edge. Commits each mode
// to the session and the settings when its choice window closes, then closes
// after the final fade.
extern const SCENE_STRATEGY g_SceneSetup;
