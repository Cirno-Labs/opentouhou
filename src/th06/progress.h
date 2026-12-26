#pragma once

#include "th06/saves.h"

#include <stdint.h>

// Applies the game's rules to the progress of score.dat (th06/saves): the
// spell card history, the clears and the practice scores. Nothing is
// counted or marked while a replay plays.

// Holds the progress of score.dat. shot is character * 2 + shot type.
typedef struct {
    SPELL_CARD_HISTORY spell_cards[SPELL_CARD_COUNT];
    CLEARS clears[SCORE_SHOT_COUNT];
    // By shot, stage and difficulty.
    PRACTICE_SCORE practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                           [SCORE_PRACTICE_DIFFICULTY_COUNT];
} PROGRESS;

extern const PROGRESS *const g_Progress;

// Empties the progress.
void Progress_Reset(void);

// Loads the clears and the practice scores of score.dat, as the title does
// when it starts.
void Progress_LoadTitleProgress(void);

// Loads the progress of score.dat as a new game starts, drawing from the
// gameplay RNG.
void Progress_LoadGameProgress(void);

// Loads the spell cards, the clears and the practice scores of score.dat.
void Progress_Load(void);

// Marks a clear of the game by shot on difficulty, with or without
// continues. Returns whether that clear was marked before.
bool Progress_MarkCleared(int32_t shot, int32_t difficulty, bool continued);

// Raises the clears of the session's shot and difficulty to the stage
// before the session's stage, outside replays.
void Progress_MarkStageReached(void);

// Marks every stage of every difficulty cleared by every shot, with and
// without continues.
void Progress_ClearAllStages(void);

// Raises the practice score of shot, stage and difficulty to score.
void Progress_KeepPracticeScore(
    int32_t shot, int32_t stage, int32_t difficulty, uint32_t score);

// Starts an attempt at spell card index, outside replays: stores the name
// and bonus and counts the attempt, up to 9999.
void Progress_AddSpellCardAttempt(
    int32_t index, const char *name, int32_t bonus);

// Counts a capture of spell card index by the session's shot, outside
// replays, and puts the shot first in its history.
void Progress_AddSpellCardCapture(int32_t index);

// Returns whether shot opens the Extra stage: a clear of Normal, Hard or
// Lunatic without continues.
bool Progress_IsExtraUnlocked(int32_t shot);

// Returns whether any shot opens the Extra stage.
bool Progress_IsAnyExtraUnlocked(void);
