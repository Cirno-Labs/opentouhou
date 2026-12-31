#pragma once

#include "th11/saves.h"

#include <stdint.h>

// Holds the records of scoreth11.dat (th11/saves) while the game runs. The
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

// Clears every record. Progress_Save does nothing until Progress_Load.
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

// Counts an attempt at spell card card in the record of character and
// partner and in the total, up to 99999, and stores the card's CP932
// name in both.
void Progress_CountSpellAttempt(
    int32_t character, int32_t partner, int32_t card, const char *name);

// Counts a capture of spell card card in the same two records.
void Progress_CountSpellCapture(
    int32_t character, int32_t partner, int32_t card);

// Marks stage, from 1 to 6, cleared on difficulty for character and
// partner, and opens its practice. Ignores Extra.
void Progress_MarkStageCleared(
    int32_t character, int32_t partner, int32_t difficulty, int32_t stage);

// Counts a clear of the game, or of Extra, on difficulty in the record of
// character and partner, up to 99999.
void Progress_CountClear(
    int32_t character, int32_t partner, int32_t difficulty);

// Returns whether any shot cleared the game on Normal or above, which
// opens Extra.
bool Progress_HasAnyClear(void);

// Opens every practice stage of every shot and difficulty, and marks
// every ending of every shot as seen on Normal or above. The key sequence
// of the spell card records calls it.
void Progress_OpenAllPractice(void);

// Marks the good or bad ending of character and partner as seen, and as
// seen on Normal or above when difficulty is. Returns whether that ending
// was seen before.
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

// Inserts entry into the high score list of character, partner and
// difficulty, above any equal score, and returns its row. Returns -1 when
// the score is too low for the list. The row keeps its reserved byte.
int32_t Progress_InsertHighScore(
    int32_t character, int32_t partner, int32_t difficulty,
    const HIGH_SCORE *entry);

// Sets the name of row entry in the high score list of character, partner
// and difficulty.
void Progress_SetHighScoreName(
    int32_t character, int32_t partner, int32_t difficulty, int32_t entry,
    const LAST_NAME *name);

// Sets the last name typed to last_name, which the next Progress_Save
// writes.
void Progress_SetLastName(const LAST_NAME *last_name);

// Keeps score as the practice score of stage, from 1 to 6, when it is
// higher. Ignores Extra.
void Progress_KeepPracticeScore(
    int32_t character, int32_t partner, int32_t difficulty, int32_t stage,
    int32_t score);

// Records that track bgm played. Ignores a number past SCORE_BGM_COUNT.
void Progress_MarkBgmHeard(int32_t bgm);
