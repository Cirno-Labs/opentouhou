#pragma once

#include "th05/scene.h"

// The first-run sound setup: starts on FM86 and FM effects whatever the
// options say, commits each mode to the session and settings as its choice
// window closes, then closes after the final fade.
extern const SCENE_STRATEGY g_SceneSetup;
