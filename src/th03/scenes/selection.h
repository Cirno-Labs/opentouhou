#pragma once

// Runs character selection, serial confirmation fades and page flips.
// Input locks and the curve cycle persist until the opening process resets.

#include "th03/scene.h"

// Resets the selection when the opening starts again, including input
// locks and curves.
void Selection_Init(void);

// Runs the story or versus selection the title's session chose, then
// begins the stage intro; a versus cancel returns to the title.
extern const SCENE_STRATEGY g_SceneSelection;
