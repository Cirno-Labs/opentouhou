#pragma once

// The high scores: REYHIES.DAT to REYHILU.DAT loaded once, changed by name
// entries, and written back at the end of the tick that changed them.

#include "th01/assets/loaders/saves.h"

// The high scores, which name entries change.
extern const HIGH_SCORES *const g_HighScores;

// Loads the high scores; lists without a user file wait for the next flush.
RESULT HighScores_Load(void);

// Returns the high scores for editing; queue the write with
// HighScores_QueueSave.
HIGH_SCORES *HighScores_Edit(void);

// Queues a write of a difficulty's list; one that failed to load is never
// written.
void HighScores_QueueSave(int32_t difficulty);

// Copies the leader of the current difficulty's list into the live session.
void HighScores_SyncSession(void);

// Writes the changed lists, marking them saved even on failure.
RESULT HighScores_FlushSaves(void);
