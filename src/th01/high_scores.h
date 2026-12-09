#pragma once

// The high scores: REYHIES.DAT to REYHILU.DAT loaded once, changed by name
// entries, and written back at the end of the tick that changed them.

#include "th01/assets/loaders/saves.h"

// The high scores, which name entries change.
extern const HIGH_SCORES *const g_HighScores;

// Loads the high scores; the lists without a user file wait for the next
// HighScores_FlushSaves.
RESULT HighScores_Load(void);

// Returns the high scores for a name entry to change; queue the write with
// HighScores_QueueSave.
HIGH_SCORES *HighScores_Edit(void);

// Queues a write of a difficulty's list for the next HighScores_FlushSaves;
// a list whose user file failed to load is never written. Unlike th02's to
// th04's, takes the difficulty: each difficulty has its own file, and the
// ending's name entry enters the end result's difficulty, which the session
// does not hold.
void HighScores_QueueSave(int32_t difficulty);

// Copies the leader of the current difficulty's list into the live session.
void HighScores_SyncSession(void);

// Writes the lists that changed since the last write to the user files of
// the load, marking them saved even on failure.
RESULT HighScores_FlushSaves(void);
