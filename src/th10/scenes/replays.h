#pragma once

#include "th10/scene.h"

// Runs the replay menu, pushed over the title: the 25 numbered replay
// slots and the stages of the replay picked.

// Runs the menu at calc priority 6 and draws its rows at draw priority 3.
// Up and down move the cursor over the slots, which open on the slot
// launched last since the scene's init, and cancel returns to the title
// menu. Confirm on a slot with a replay shows its stages, the ones it lacks
// skipped; cancel returns to the slots. Confirm on a stage shows the loading
// text and, 32 calcs later, starts the replay from that stage.
extern const SCENE_STRATEGY g_SceneReplays;
