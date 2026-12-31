#pragma once

#include "th11/scene.h"

// Runs the player data screen, the score entry and the replay save into
// the numbered slots.

// Runs the player data screen at calc priority 6 and draws it at draw
// priority 54. Cancel returns to the title menu.
extern const SCENE_STRATEGY g_SceneScores;

// Runs the score entry, where the player types the name of a high score.
extern const SCENE_STRATEGY g_SceneScoreEntry;

// Runs the replay save, where the player picks a slot and names the
// replay.
extern const SCENE_STRATEGY g_SceneReplaySave;

// Clears the state of the three scenes and the dates they show.
void Scores_Reset(void);

// Reads the date that the three scenes show from the host clock, outside
// game ticks.
void Scores_UpdateDates(void);
