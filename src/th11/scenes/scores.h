#pragma once

#include "th11/scene.h"

// Owns player-data navigation, spell histories and the unlock sequence.
// Caches local calendar fields outside the simulation lifetime.

extern const SCENE_STRATEGY g_SceneScores;

void Scores_Reset(void);

// Updates local calendar fields from live progress outside game ticks.
void Scores_UpdateDates(void);
