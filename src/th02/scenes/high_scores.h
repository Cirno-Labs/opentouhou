#pragma once

// The high-score screens: the score view of every difficulty, and the
// name entry of a run.

#include "th02/scene.h"

// Returns internal_score * 10 + continues with 32-bit wrap; ending scores
// are already in these units.
int32_t HighScores_GetMainScore(int32_t internal_score, uint16_t continues);

// Shows the high scores, then begins the title again: for 2000 frames from
// the title's menu, for 350 after a demo, which also begins OP as the title
// would.
extern const SCENE_STRATEGY g_SceneScoreBrowse;

// Runs the name entry after a game over or the ending; a score that does
// not qualify only waits for release and press.
extern const SCENE_STRATEGY g_SceneScoreEntry;
