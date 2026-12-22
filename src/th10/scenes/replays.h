#pragma once

#include "th10/scene.h"

// Runs the replay menu, pushed over the title: the 25 numbered replay
// slots and the stages of the replay picked.

// Runs the menu at calc priority 6 and draws its rows at draw priority 3.
// Up and down move the cursor over the slots, and cancel returns to the
// title menu. The port reads no replay file yet, so every slot shows empty
// and confirm does nothing, as the original does on an empty slot.
extern const SCENE_STRATEGY g_SceneReplays;
