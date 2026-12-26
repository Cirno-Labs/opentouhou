#pragma once

// Runs character select, serial confirmation fades and page flips.
// Input locks and the curve cycle persist until the opening process resets.

#include "th03/scene.h"

// Resets the character select when the opening starts again.
void Select_Init(void);

// Runs the character select the title chose; a versus cancel returns to the
// title.
extern const SCENE_STRATEGY g_SceneSelect;
