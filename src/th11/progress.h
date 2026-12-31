#pragma once

#include "th11/saves.h"

#include <stdint.h>

// Owns live score records and player progress.
// Exposes a const view for menus and queues snapshots through th11/saves.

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

// Clears live records and disables saving until Progress_Load.
void Progress_Reset(void);

// Sets the records and settings to a new file's defaults, then reads
// scoreth11.dat over them.
void Progress_Load(void);

// Queues the records and settings for writing to scoreth11.dat, which the
// next Saves_Write writes. Does nothing before Progress_Load.
void Progress_Save(void);

// Returns the record of character and partner.
const SCORE_RECORD *Progress_GetRecord(int32_t character, int32_t partner);

// Counts a game of character and partner in its record, up to 99999.
void Progress_CountPlay(int32_t character, int32_t partner);

// Counts a calc played with character and partner in its record.
void Progress_CountPlayFrame(int32_t character, int32_t partner);

// Counts an attempt in the shot and total records, up to 99999.
// Copies the card's CP932 name into both histories.
void Progress_CountSpellAttempt(
    int32_t character, int32_t partner, int32_t card, const char *name);

// Counts a capture of spell card card the same way.
void Progress_CountSpellCapture(
    int32_t character, int32_t partner, int32_t card);

// Marks stage 1..6 cleared and opens its practice. Ignores Extra.
void Progress_MarkStageCleared(
    int32_t character, int32_t partner, int32_t difficulty, int32_t stage);

// Counts a clear of the game, or of Extra, on difficulty in the record of
// character and partner, up to 99999.
void Progress_CountClear(
    int32_t character, int32_t partner, int32_t difficulty);

// Returns whether a good ending on Normal or above opened Extra.
bool Progress_HasAnyClear(void);

// Opens every practice stage of every shot and difficulty, and marks every
// shot as having cleared the game, with the flags beside the clears, as
// the spell record's key sequence does.
void Progress_OpenAllPractice(void);

// Marks the ending seen and assigns its difficulty flag.
// Returns whether that ending was seen before.
bool Progress_MarkEnding(
    int32_t character, int32_t partner, int32_t difficulty, bool good);

// Returns whether any shot saw its good ending, which lets the skip
// button speed up the staff roll.
bool Progress_HasSeenGoodEnding(void);

// Writes lists over the high scores of every record and last_name over
// the last name typed, then queues them as Progress_Save does.
void Progress_SaveHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_SLOT_COUNT],
    const LAST_NAME *last_name);

// Inserts before an equal score in the selected ten-row list. Preserves
// the target row's reserved byte and returns its index, or -1.
int32_t Progress_InsertHighScore(
    int32_t character, int32_t partner, int32_t difficulty,
    const HIGH_SCORE *entry);

// Copies all nine name bytes into one row of the selected list.
void Progress_SetHighScoreName(
    int32_t character, int32_t partner, int32_t difficulty, int32_t entry,
    const LAST_NAME *name);

// Sets the last name typed to last_name, which the next Progress_Save
// writes.
void Progress_SetLastName(const LAST_NAME *last_name);

// Keeps a higher score for practice stage 1..6. Ignores Extra.
void Progress_KeepPracticeScore(
    int32_t character, int32_t partner, int32_t difficulty, int32_t stage,
    int32_t score);

// Records that track bgm played. Ignores a number past SCORE_BGM_COUNT.
void Progress_MarkBgmHeard(int32_t bgm);
