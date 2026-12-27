#pragma once

#include "th095/scene.h"

// Runs the option menu, pushed over the title: the pad's photo, aim and
// menu buttons, the window mode and the music and sound effect volumes.

// Runs the menu at calc priority 4. The volumes change the settings at
// once; the buttons and the window mode take effect as the menu closes.
extern const SCENE_STRATEGY g_SceneOptions;
