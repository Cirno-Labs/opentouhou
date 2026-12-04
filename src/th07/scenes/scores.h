#pragma once

#include "th07/scene.h"

// Runs the result scene: the score browser from the title with the high
// scores, the spell cards and the play statistics, and after a game the
// name entry, the statistics and the replay save menu. Loads the high
// score lists and the last name from score.dat when it starts, and saves
// score.dat when it ends, with two draws from the gameplay RNG. Both run
// at calc priority 14 and draw priority 13.

// Opens the score browser.
extern const SCENE_STRATEGY g_SceneScoreBrowse;

// Opens the name entry, or after a practice game records a better practice
// score and opens the replay save menu.
extern const SCENE_STRATEGY g_SceneScoreEntry;
