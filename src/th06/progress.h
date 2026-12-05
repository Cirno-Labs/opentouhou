#pragma once

#include "th06/saves.h"

#include <stdint.h>

// Keeps the progress of score.dat during play: the spell card history,
// the clears and the practice scores. th06/saves reads and writes the
// file; this module applies the game's rules to what it holds. Nothing
// is counted or marked while a replay plays.

// Holds the progress of score.dat. shot is character * 2 + shot type.
typedef struct {
    SPELL_CARD_RECORD spell_cards[SPELL_CARD_COUNT];
    CLEAR_RECORD clears[SCORE_SHOT_COUNT];
    // By shot, stage and difficulty.
    PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                            [SCORE_PRACTICE_DIFFICULTY_COUNT];
} PROGRESS;

extern const PROGRESS *const g_Progress;

// Empties the progress.
void Progress_Reset(void);

// Loads the clears and the practice scores of score.dat, as the title does
// when it starts.
void Progress_LoadTitleProgress(void);

// Loads the progress as a new game starts. Fills each spell card with
// bytes from the gameplay RNG, as the original's uninitialized memory,
// then loads the spell cards, the clears and the practice scores of
// score.dat. Sets the session's high score to the best of the shot and
// difficulty, or in a practice to the practice score of the stage.
void Progress_LoadGameProgress(void);

// Loads the spell cards, the clears and the practice scores of score.dat.
void Progress_Load(void);

// Marks a clear of the game by shot on difficulty, with or without
// continues. Returns whether that clear was marked before.
bool Progress_MarkCleared(int32_t shot, int32_t difficulty, bool continued);

// Raises the clears of the session's shot and difficulty to the stage
// before the session's stage, outside replays. A run that used continues
// raises only the clears with continues.
void Progress_MarkStageReached(void);

// Marks every stage of every difficulty cleared by every shot, with and
// without continues.
void Progress_ClearAllStages(void);

// Raises the practice score of shot, stage and difficulty to score.
void Progress_KeepPracticeScore(
    int32_t shot, int32_t stage, int32_t difficulty, uint32_t score);

// Starts an attempt at spell card index, outside replays: stores the CP932
// name as the original's strcpy does, and resets the attempts and captures
// when the byte sum of the name differs from the stored one. Then stores
// bonus and counts the attempt, up to 9999. A name that does not fit the
// card is cut at 35 bytes, where the original overflows.
void Progress_AddSpellCardAttempt(
    int32_t index, const char *name, int32_t bonus);

// Counts a capture of spell card index by shot_type, outside replays, and
// puts shot_type first in its history.
void Progress_AddSpellCardCapture(int32_t index, int32_t shot_type);

// Returns whether shot opens the Extra stage: a clear of Normal, Hard or
// Lunatic without continues. A clear of Easy and a clear with continues do
// not count.
bool Progress_IsExtraUnlocked(int32_t shot);

// Returns whether any shot opens the Extra stage.
bool Progress_IsAnyExtraUnlocked(void);
