#pragma once

// Shows the selected difficulty's high score list and qualifying name entry
// with fades. The scene owns the high scores and saves them after a name entry.

#include "th03/assets/loaders/saves.h"
#include "th03/scene.h"

// Writes the high scores to the user files when a name entry changed them
// since the last write.
RESULT HighScores_FlushSaves(void);

// Shows the scores from the title, or enters a name after a story, then
// moves on to the bonus, the continue prompt or the opening.
extern const SCENE_STRATEGY g_SceneHighScores;

// The high scores, which the name entry changes.
extern const HIGH_SCORES *const g_HighScores;
