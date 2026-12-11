#pragma once

#include "th07/scene.h"

// Runs the result scene: the score browser from the title, and after a game
// the name entry, the statistics and the replay save menu, at calc priority
// 14 and draw priority 13. Saving score.dat draws twice from the gameplay RNG.

// Opens the score browser: the high scores, the spell cards and the play
// statistics. Both scenes load the high score lists and the last name from
// score.dat when they start, and save score.dat when they end.
extern const SCENE_STRATEGY g_SceneScoreBrowse;

// Opens the name entry, or after a practice game records a better practice
// score and opens the replay save menu.
extern const SCENE_STRATEGY g_SceneScoreEntry;
