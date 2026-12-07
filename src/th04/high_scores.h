#pragma once

// The high scores: GENSOU.SCR loaded once, decoded a list at a time into the
// scratch lists of the running process as the original OP, MAIN and MAINE
// do, and written back at the end of the tick that changed it. OP also keeps
// the clear masks it scans.

#include "th04/assets/loaders/saves.h"

typedef struct {
    // OP: the Reimu and Marisa lists of the shown rank. MAIN and MAINE: the
    // selected list, which stays encoded after HighScores_QueueSave.
    HIGH_SCORE_LIST first;
    HIGH_SCORE_LIST second;
    uint8_t cleared[CHARACTER_COUNT][HIGH_SCORE_RANK_COUNT];
    uint8_t extra_unlocked;
} HIGH_SCORES;

// The scratch lists and clear masks of the running process.
extern const HIGH_SCORES *const g_HighScores;

// Loads GENSOU.SCR, with no write queued. A missing user file stays missing
// until a list changes.
RESULT HighScores_Load(void);
void HighScores_Unload(void);

// Starts a process with cleared scratch and masks, as each original
// executable does; its kind selects the keys, recreation and saving.
void HighScores_BeginProcess(PROGRAM_KIND program);
void HighScores_EndProcess(void);

// OP: decodes both lists of a rank. Checks the whole first checksum and the
// low byte of the second. Returns true when that failed and all ten lists
// were recreated, which also decodes second again.
bool HighScores_LoadRanking(uint8_t rank);

// OP: scans the ranks until a recreation, keeping masks of 3 or less and the
// Extra marker. Easy contributes no Extra bits.
void HighScores_ReadClearData(void);

// MAIN and MAINE: decodes the list of a character and rank into first, or
// recreates all ten and returns true. Recreation keeps the unused scratch
// bytes; MAIN draws one key word, OP and MAINE two.
bool HighScores_LoadList(CHARACTER character, uint8_t rank);

// Returns the scratch lists for a name entry to change; queue the write with
// HighScores_QueueSave.
HIGH_SCORES *HighScores_Edit(void);

// Encodes the loaded list into the file now, drawing its keys, and queues a
// write for the next HighScores_FlushSaves. MAINE rekeys all ten lists with
// 22 draws and leaves first holding the encoded last list.
void HighScores_QueueSave(void);

// MAINE: adds a shot's bit to the loaded list's clear mask, replacing a mask
// above 3.
void HighScores_MarkClear(SHOT_TYPE shot);

// Writes GENSOU.SCR to the user files when it changed since the last write.
RESULT HighScores_FlushSaves(void);

// MAIN: loads the first place's score digits of a character and rank.
void HighScores_LoadTop(
    CHARACTER character, uint8_t rank, uint8_t out[HIGH_SCORE_DIGITS]);

// MAIN: loads even without turbo and, with it, queues a ranked Continue
// entry. Extra entries use the stage-one marker.
void HighScores_SaveContinue(
    CHARACTER character, uint8_t rank, STAGE stage, bool turbo,
    const uint8_t digits[HIGH_SCORE_DIGITS]);
