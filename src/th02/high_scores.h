#pragma once

// The high scores: HUUHI.DAT loaded once, changed by name entries and marked
// clears, and written back at the end of the tick that changed it.

#include "th02/assets/loaders/saves.h"
#include "th02/session.h"

// The high scores, which name entries and marked clears change.
extern const HIGH_SCORES *const g_HighScores;

// Loads the high scores, with no write queued.
RESULT HighScores_Load(void);

// Returns the high scores for a name entry to change; queue the write with
// HighScores_QueueSave.
HIGH_SCORES *HighScores_Edit(void);

// Queues a write of the high scores for the next HighScores_FlushSaves.
void HighScores_QueueSave(void);

// Marks a clear as Saves_MarkClear does and saves it at the next
// HighScores_FlushSaves. Unlike th04's, takes extra: th02 keeps the Extra
// clears as bits of list 3, not in an Extra list of their own.
void HighScores_MarkClear(SHOT_TYPE_ID shot_type, bool extra);

// Writes HUUHI.DAT to the user files when the high scores changed since the
// last write.
RESULT HighScores_FlushSaves(void);

// Returns internal_score * 10 + continues with 32-bit wrap, the units of the
// lists; ending scores are already in these units.
int32_t HighScores_GetMainScore(int32_t internal_score, uint16_t continues);
