#pragma once

#include "th07/saves.h"

#include <stdint.h>

// Keeps the progress of score.dat during play: the spell card history,
// the clears, the practice scores and the play statistics. th07/saves reads and
// writes the file; this module applies the game's rules to what it holds.
// Nothing is counted or marked while a replay plays.

// Holds the progress of score.dat. shot is a shot_index.
typedef struct {
    CLEARS clears[SCORE_SHOT_COUNT];
    // By shot, stage and difficulty.
    PRACTICE_SCORE practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                           [SCORE_PRACTICE_DIFFICULTY_COUNT];
    SPELL_CARD_HISTORY spell_cards[SPELL_CARD_COUNT];
    PLAY_STATS play_stats;
} PROGRESS;

extern const PROGRESS *const g_Progress;

// Empties the progress and stops the played time.
void Progress_Reset(void);

// Loads the clears, the practice scores and the spell cards of score.dat,
// as the title does when it starts.
void Progress_LoadTitleProgress(void);

// Loads the progress as a new game starts: empties the spell cards, then
// sets the session's high score and its continues to the best of the shot
// and difficulty, and loads the spell cards, the clears and the practice
// scores of score.dat. Keeps the spell cards for Progress_RestoreSpellCards.
// In a practice, sets the high score to the practice score of the stage
// and counts the play of that practice score, in replays too.
void Progress_LoadGameProgress(void);

// Loads the play statistics of score.dat, or empty ones, as the game does
// when it starts.
void Progress_LoadPlayStats(void);

// Loads the spell cards and the clears of score.dat, marks the clears of
// Phantasm as Progress_UnlockPhantasm does, then loads the practice scores.
void Progress_Load(void);

// Saves score.dat as the result screen does when a game starts and when
// the game ends: reloads the progress with Progress_Load, then writes it
// back with the high scores and the last name of the file. Draws the
// file's key and random byte from the gameplay RNG.
void Progress_Save(void);

// Saves score.dat from lists, last_name and the progress. Draws the file's
// key and random byte from the gameplay RNG.
void Progress_SaveHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const LAST_NAME *last_name);

// Marks a clear of the game by shot on difficulty, with or without
// continues. Returns whether that clear was marked before. The Extra and
// Phantasm stages mark only the clear without continues, as the original's
// stage end does.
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

// Starts an attempt at spell card index by the session's shot, outside
// replays: stores the CP932 name as the original's strcpy does, and resets
// the counts when the card's checksum does not match. Then counts the
// attempt for the shot and for every shot, up to 9999. A name that does
// not fit the card is cut at 48 bytes, where the original overflows.
// Unlike th06's, it takes no bonus: th07 keeps the best bonus of a capture.
void Progress_AddSpellCardAttempt(int32_t index, const char *name);

// Counts a capture of spell card index with bonus by the session's shot,
// outside replays, for the shot and for every shot: the best bonus and the
// captures, up to 9999. Unlike th06's, it takes the bonus, as th07 keeps
// the best bonus of a capture where th06 stores it at the attempt.
void Progress_AddSpellCardCapture(int32_t index, int32_t bonus);

// Puts back the spell cards as Progress_LoadGameProgress loaded them, as
// the result screen does when the game records no score.
void Progress_RestoreSpellCards(void);

// Marks Phantasm cleared for every shot that cleared Extra without
// continues, once 60 spell cards are captured, as the original does each
// time it asks whether Phantasm is open.
void Progress_UnlockPhantasm(void);

// Counts a play of the session's shot and difficulty, outside replays,
// and a retry and a practice when the game is one, each up to 999999.
void Progress_CountPlay(void);

// Counts a continue of the session's shot and difficulty, outside replays,
// as a play and as a continue, each up to 999999.
void Progress_CountContinue(void);

// Counts a clear of the session's difficulty, outside replays.
void Progress_CountClear(void);

// Sets the clears of every difficulty to the sum of the clears by
// difficulty, as the statistics screen does when it shows them.
void Progress_SumClears(void);

// Adds the wall clock time since the program's start, or since the last
// call, to the run time. A reset does not restart it.
void Progress_AddRunTime(void);

// Starts measuring the played time from now, without adding.
void Progress_StartPlayTime(void);

// Adds the time since the played time last started or added to the
// played time, in replays too.
void Progress_AddPlayTime(void);

// Outside replays, adds the played time as Progress_AddPlayTime does. Then
// stops measuring it, so that the next add counts from the wall clock's
// start.
void Progress_StopPlayTime(void);

// Returns whether shot opens the Extra stage: a clear of Easy, Normal,
// Hard or Lunatic without continues.
bool Progress_IsExtraUnlocked(int32_t shot);

// Returns whether any shot opens the Extra stage.
bool Progress_IsAnyExtraUnlocked(void);

// Returns whether shot opens the Phantasm stage: a clear of Phantasm
// without continues, as Progress_UnlockPhantasm marks it.
bool Progress_IsPhantasmUnlocked(int32_t shot);

// Returns whether any shot opens the Phantasm stage.
bool Progress_IsAnyPhantasmUnlocked(void);
