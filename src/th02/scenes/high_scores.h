#pragma once

// The high-score screens: the score view of every difficulty, and the
// name entry of a run.

#include "th02/assets/loaders/saves.h"
#include "th02/scene.h"

// Marks a clear as Saves_MarkClear does and returns its list index, or
// -1 for a normal clear with continues; a marked clear is saved at the
// next HighScores_FlushSaves.
int8_t HighScores_MarkClear(
    uint8_t shot_type, bool extra, uint16_t continues_used);

// Writes HUUHI.DAT to the user files when the high scores changed since the
// last write.
RESULT HighScores_FlushSaves(void);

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

// The high scores, which the entry and marked clears change.
extern const HIGH_SCORES *const g_HighScores;
