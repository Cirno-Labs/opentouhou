#pragma once

#include "th095/saves.h"

#include <stdint.h>

// Holds the records of scoreth095.dat (th095/saves) while the game runs.
// The scene select reads them through g_Progress to lock the levels not
// reached and to show the totals.

typedef struct {
    SCORE_RECORD records[SCORE_SCENE_SLOT_COUNT];
    SCORE_SETTINGS settings;
} PROGRESS;

extern const PROGRESS *const g_Progress;

// Clears every record, as before start-up loads scoreth095.dat.
void Progress_Reset(void);

// Sets the records and settings to a new file's defaults, then reads
// scoreth095.dat over them.
void Progress_Load(void);

// Queues the records and settings for writing to scoreth095.dat, which the
// next Saves_Write writes. Does nothing before Progress_Load.
void Progress_Save(void);

// Returns the record of scene of level, both from 0.
const SCORE_RECORD *Progress_GetRecord(int32_t level, int32_t scene);

// Returns whether level, from 0, is open: the first always is, another
// when the level before it saw enough photos, when enough scenes are
// captured, or when enough of the level before it are.
bool Progress_IsLevelOpen(int32_t level);

// Returns the last level, from 0, before the first locked one.
int32_t Progress_GetLastOpenLevel(void);

// Counts the captured scenes of every level.
int32_t Progress_CountCaptures(void);

// Adds up the high scores of every scene.
int32_t Progress_GetTotalScore(void);

// Forgets the best shot of scene of level, both from 0, whose file is
// missing: its score and its time become 0. The scene select calls it.
void Progress_DropBestShot(int32_t level, int32_t scene);

// Locks or unlocks the best shot of scene of level, both from 0, when its
// record is saved, so that a better photo does not replace it.
void Progress_ToggleBestShotLock(int32_t level, int32_t scene);

// Keeps the best shot of the scene of file: its score, taken at time, a
// time_t of 32 bits, and the checksum and slowdown of file. The record
// becomes saved.
void Progress_RecordBestShot(
    const BEST_SHOT *file, const SCORE_BEST_SHOT *shot, int32_t time);

// Keeps the scene picked last, as the scene select shows it: the level and
// the scene, both from 0.
void Progress_SetLastScene(int32_t level, int32_t scene);

// Keeps a cleared run of scene of level, both from 0: its record becomes
// saved and captured, and score, with slow_rate in percent, replaces the
// high score when higher.
void Progress_RecordClear(
    int32_t level, int32_t scene, int32_t score, float slow_rate);

// Counts a photo of scene of level, both from 0, in the record's attempts,
// up to SCORE_ATTEMPT_COUNT_MAX.
void Progress_CountAttempt(int32_t level, int32_t scene);

// Returns the cursor of group's labels, below SCORE_LABEL_CURSOR_BYTES,
// and moves it to the next of count labels, back to 0 after the last.
int32_t Progress_TakeNextLabel(int32_t group, int32_t count);

// Returns the name that the last replay was saved under: eight bytes of
// the ASCII name keys, padded with spaces, and a NUL.
const char *Progress_GetReplayName(void);

// Keeps name, at most eight bytes, as the name of the replay saved last.
void Progress_SetReplayName(const char *name);
