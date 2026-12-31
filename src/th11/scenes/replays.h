#pragma once

#include "th11/scene.h"

// Runs the replay menu, pushed over the title: the numbered replay slots
// and the stages of the replay picked.

// Runs the replay menu at calc priority 6 and draws its rows at draw
// priority 54. It opens on the slot of the replay played last.
extern const SCENE_STRATEGY g_SceneReplays;

// Forgets the slot of the replay played last.
void Replays_Reset(void);
