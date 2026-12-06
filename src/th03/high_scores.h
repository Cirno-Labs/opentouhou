#pragma once

// The high scores: loaded once, changed by name entries, and written back at
// the end of the tick that changed them.

#include "th03/assets/loaders/saves.h"

// The high scores, which name entries change.
extern const HIGH_SCORES *const g_HighScores;

// Loads the high scores, with no write queued.
RESULT HighScores_Load(void);

// Returns the high scores for a name entry to change; queue the write with
// HighScores_QueueSave.
HIGH_SCORES *HighScores_Edit(void);

// Queues a write of the high scores for the next HighScores_FlushSaves.
void HighScores_QueueSave(void);

// Writes the high scores to the user files when a name entry changed them
// since the last write.
RESULT HighScores_FlushSaves(void);
