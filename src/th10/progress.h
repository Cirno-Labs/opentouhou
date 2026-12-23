#pragma once

#include "th10/saves.h"

#include <stdint.h>

// Holds the records of scoreth10.dat (th10/saves) while the game runs. The
// title's menus read them through g_Progress to lock what is not reached.

typedef struct {
    SCORE_RECORD records[SCORE_SHOT_SLOT_COUNT];
    SCORE_SETTINGS settings;
} PROGRESS;

// Holds a high score list, best first, as a record holds it.
typedef struct {
    HIGH_SCORE entries[HIGH_SCORE_LIST_SIZE];
} HIGH_SCORE_LIST;

// Holds the name typed last, eight CP932 bytes and a NUL.
typedef struct {
    uint8_t name[HIGH_SCORE_NAME_BYTES];
} LAST_NAME;

extern const PROGRESS *const g_Progress;

// Clears every record, as before the title's loading loads scoreth10.dat.
void Progress_Reset(void);

// Sets the records and settings to a new file's defaults, then reads
// scoreth10.dat over them.
void Progress_Load(void);

// Queues the records and settings for writing to scoreth10.dat, which the
// next Saves_Write writes. Does nothing before Progress_Load.
void Progress_Save(void);

// Returns the record of character and shot type.
const SCORE_RECORD *Progress_GetRecord(int32_t character, int32_t shot_type);

// Counts a game of character and shot type in its record, up to 99999.
void Progress_CountPlay(int32_t character, int32_t shot_type);

// Counts a calc played with character and shot type in its record.
void Progress_CountPlayFrame(int32_t character, int32_t shot_type);

// Counts an attempt at spell card card in the record of character and shot
// type and in the record of all shots, up to 99999, and stores name, the
// card's Shift-JIS name, in both.
void Progress_CountSpellAttempt(
    int32_t character, int32_t shot_type, int32_t card, const char *name);

// Counts a capture of spell card card the same way.
void Progress_CountSpellCapture(
    int32_t character, int32_t shot_type, int32_t card);

// Marks the session's stage cleared on its difficulty in the record of its
// character and shot type, which opens its practice. Extra marks nothing.
void Progress_MarkStageCleared(void);

// Counts a clear of the game, or of Extra, on difficulty in the record of
// character and shot type, up to 99999.
void Progress_CountClear(
    int32_t character, int32_t shot_type, int32_t difficulty);

// Returns whether any shot cleared the game, which opens Extra.
bool Progress_HasAnyClear(void);

// Opens every practice stage of every shot and difficulty, and marks every
// shot as having cleared the game, with the flags beside the clears, as
// the spell record's key sequence does.
void Progress_OpenAllPractice(void);

// Marks the ending of character and shot type seen, the good one when
// good, which also marks a good ending seen. Returns whether the shot had
// seen that ending before.
bool Progress_MarkEnding(int32_t character, int32_t shot_type, bool good);

// Returns whether any shot saw its good ending, which lets the skip
// button speed up the staff roll.
bool Progress_HasSeenGoodEnding(void);

// Writes lists over the high scores of every record and last_name over
// the last name typed, then queues them as Progress_Save does.
void Progress_SaveHighScoreLists(
    const HIGH_SCORE_LIST lists[DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT],
    const LAST_NAME *last_name);

// Sets the last name typed to last_name, which the next Progress_Save
// writes.
void Progress_SetLastName(const LAST_NAME *last_name);

// Keeps the run's score as the best of its practice stage when it is
// higher.
void Progress_KeepPracticeScore(void);

// Records that track bgm played. Ignores a number past SCORE_BGM_COUNT.
void Progress_MarkBgmHeard(int32_t bgm);
