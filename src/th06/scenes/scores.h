#pragma once

#include "th06/scene.h"

// Runs the result scene: the score browser from the title, and after a
// game the name entry, the statistics and the replay save menu. Loads the
// high score lists from score.dat when it starts, and saves score.dat when
// it ends, with two draws from the gameplay RNG. Both run at calc priority
// 13 and draw priority 12.

// Opens the score browser.
extern const SCENE_STRATEGY g_SceneScoreBrowse;

// Opens the name entry, or after a practice game records a better practice
// score and requests the title at once.
extern const SCENE_STRATEGY g_SceneScoreEntry;
