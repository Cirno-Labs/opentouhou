#pragma once

#include "th11/scene.h"

// Owns player-data navigation, score name entry and numbered replay saving.
// Caches local calendar fields outside the simulation lifetime.

extern const SCENE_STRATEGY g_SceneScores;
extern const SCENE_STRATEGY g_SceneScoreEntry;
extern const SCENE_STRATEGY g_SceneReplaySave;

void Scores_Reset(void);

// Updates local calendar fields from live progress outside game ticks.
void Scores_UpdateDates(void);
