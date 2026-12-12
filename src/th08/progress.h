#pragma once

#include "th08/saves.h"

#include <stdint.h>

// Keeps the progress of score.dat during play: the spell card records,
// the clears, the practice scores, the Last Words open, the play
// statistics and the score entry of the game being played. th08/saves
// reads and writes the file; this module applies the game's rules to what
// it holds. The original keeps all of it in its GameManager. A shot is a
// SHOT_TYPE_ID, as run.character holds it.

// Names the difficulty of the Last Words, after the difficulties.
#define PROGRESS_LAST_WORD_DIFFICULTY 5

// Holds the progress of score.dat.
typedef struct {
    CLEARS clears[SCORE_SHOT_SLOT_COUNT]; // by shot, then every shot
    PRACTICE_SCORES practice[SCORE_SHOT_COUNT];
    SPELL_CARD_HISTORY spell_cards[SPELL_CARD_COUNT];
    LAST_WORDS last_words;
    PLAY_STATS play_stats;
    // Holds the score entry of the game being played. The result screen
    // fills in the rest when it enters the score.
    HIGH_SCORE entry;
} PROGRESS;

extern const PROGRESS *const g_Progress;

// Empties the progress and stops the played time.
void Progress_Reset(void);

// Loads the clears, the practice scores, the spell cards and the Last
// Spells of score.dat, as the title does when it starts.
void Progress_LoadTitleProgress(void);

// Loads the progress as a new game starts: empties the spell cards, then
// sets the session's high score and its continues to the best of the shot
// and difficulty, and loads the spell cards, the clears and the practice
// scores of score.dat. Keeps the spell cards for Progress_RestoreSpellCards
// and starts the score entry with the shot and difficulty. In a practice,
// sets the high score to the practice score of the stage, counts the play
// of that practice score and marks the shot practised, in replays too.
void Progress_LoadGameProgress(void);

// Loads the play statistics of score.dat, or empty ones, as the game does
// when it starts.
void Progress_LoadPlayStats(void);

// Loads the spell cards, the clears and the practice scores of score.dat,
// as the result screen does outside a game.
void Progress_Load(void);

// Saves score.dat as the result screen does when a game starts and when
// the game ends: sums the totals as Progress_SumTotals does, then writes
// the progress with the high scores and the last name of the file. While
// the session's score is disabled, the spell cards of the file replace
// those of the progress first. Draws the file's key and random byte from
// the gameplay RNG.
void Progress_Save(void);

// Saves score.dat from lists, last_name and the progress, after adding
// the run time as Progress_AddRunTime does. Draws the file's key and
// random byte from the gameplay RNG.
void Progress_SaveHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const LAST_NAME *last_name);

// Marks the session's stage cleared by its shot on its difficulty, for the
// shot and for every shot, outside replays: without continues only when
// the run used none, and with continues always.
void Progress_MarkStageCleared(void);

// Marks a clear of the Extra stage by the session's shot outside replays,
// as the original's stage end does: CLEAR_FINAL_A without continues for
// the shot, and with continues for every shot. Counts a clear of the
// difficulty but not of the totals.
void Progress_MarkExtraCleared(void);

// Marks a clear of the game by shot on difficulty at final stage stage,
// for the shot and for every shot, as the ending does: CLEAR_FINAL_B for
// stage 6B and CLEAR_FINAL_A for any other. A clear with continues marks
// only the clear with continues. Counts a clear of the difficulty and of
// the totals, and marks the ending's two pieces of music heard. Returns
// whether the shot had the same clear, with continues as the run had them,
// on Easy, Normal, Hard or Lunatic before.
bool Progress_MarkCleared(
    int32_t shot, int32_t difficulty, int32_t stage, bool continued);

// Returns whether the ending of shot may be skipped, as the clear of shot
// stores it, and clears that mark. Marks the ending's music heard.
bool Progress_TakeEndingSkip(int32_t shot);

// Marks every stage and final of every difficulty cleared by every shot,
// with and without continues, and counts an attempt at every spell card
// by every shot, without sealing the records again.
void Progress_ClearAllStages(void);

// Raises the practice score of shot, stage and difficulty to score.
void Progress_KeepPracticeScore(
    int32_t shot, int32_t stage, int32_t difficulty, uint32_t score);

// Starts an attempt at spell card index by the session's shot, outside
// replays: stores the CP932 name and comment as the original's strcpy
// does, and resets the counts when the card's checksum does not match.
// Then counts the attempt for the shot and for every shot, up to 9999, in
// the counts of spell card practice while the session practises a spell
// card, and stores the session's difficulty. Text that does not fit is cut
// at 47 bytes, where the original overflows.
void Progress_AddSpellCardAttempt(
    int32_t index, const char *name, const char *comment);

// Counts a capture of spell card index with bonus by the session's shot,
// outside replays, for the shot and for every shot: the best bonus and the
// captures, up to 9999, in the counts of spell card practice while the
// session practises a spell card. There it also stores note and note2 as
// CP932, cut at 63 bytes and padded with zeros. Stores the session's
// difficulty and counts the capture in the score entry.
void Progress_AddSpellCardCapture(
    int32_t index, int32_t bonus, const char *note, const char *note2);

// Puts back the spell cards as Progress_LoadGameProgress loaded them, as
// the result screen does when the game records no score.
void Progress_RestoreSpellCards(void);

// Counts a play of the session's shot and difficulty, and a retry and a
// practice when the game is one, each up to 999999. Counts nothing in
// replays, in spell card practice or while the score is disabled.
void Progress_CountPlay(void);

// Counts a continue of the session's shot and difficulty as a play and as
// a continue, each up to 999999.
void Progress_CountContinue(void);

// Counts a pause into the score entry of the game being played.
void Progress_CountPause(void);

// Sets the clears and the continues of the totals to their sums over the
// difficulties, as the result screen does when it opens.
void Progress_SumTotals(void);

// Marks piece of music bgm heard, for the music room.
void Progress_MarkBgmHeard(int32_t bgm);

// Adds the wall clock time since the program's start, or since the last
// call, to the run time. A wall clock that went backward adds nothing.
void Progress_AddRunTime(void);

// Starts measuring the played time from now, without adding.
void Progress_StartPlayTime(void);

// Adds the time since the played time last started or added to the
// played time, in replays too. A wall clock that went backward measures
// from its start.
void Progress_AddPlayTime(void);

// Outside replays, adds the played time as Progress_AddPlayTime does. Then
// stops measuring it, so that the next add counts from the wall clock's
// start.
void Progress_StopPlayTime(void);

// Returns whether shot opens the Extra stage: a team that cleared Final B
// without continues on Easy, Normal, Hard or Lunatic, or any character
// alone.
bool Progress_HasExtraOpen(int32_t shot);

// Returns whether any team opens the Extra stage.
bool Progress_AnyShotHasExtraOpen(void);

// Returns whether shot cleared Final A, with continues or without, on
// Easy, Normal, Hard or Lunatic, or whether shot is a character alone.
bool Progress_HasClearedFinalA(int32_t shot);

// Returns whether any team cleared Final A.
bool Progress_AnyShotHasClearedFinalA(void);

// Returns whether every team opens the Extra stage, which opens the
// characters alone.
bool Progress_AllShotsHaveExtraOpen(void);

// Returns whether spell card card was met: attempted by any shot, in a
// game or in spell card practice, or for a Last Word, opened.
bool Progress_IsSpellCardSeen(int32_t card);

// Returns whether any shot attempted spell card card, in a game or in spell
// card practice.
bool Progress_WasAttempted(int32_t card);

// Returns whether Last Word card, from SPELL_CARD_FIRST_LAST_WORD on, is
// open.
bool Progress_IsLastWordOpen(int32_t card);

// Returns the difficulty of spell card card, from DIFFICULTY_EASY to
// DIFFICULTY_EXTRA, or PROGRESS_LAST_WORD_DIFFICULTY for a Last Word.
int32_t Progress_GetSpellCardDifficulty(int32_t card);

// Returns whether card is one of the 43 Last Spells the original lists,
// which the spell card practice marks "Last".
bool Progress_IsLastSpell(int32_t card);

// Opens each Last Word whose condition the progress meets: Final B
// clears without continues by enough shots, enough captures in spell
// card practice, or given cards captured or attempted. Never closes one.
void Progress_UnlockLastWords(void);
