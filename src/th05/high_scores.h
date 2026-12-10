#pragma once

#include "th05/assets/loaders/saves.h"

// The high scores: GENSOU.SCR loaded once, decoded a list at a time into the
// scratch list of the running process as the original OP, MAIN and MAINE
// do, and written back at the end of the tick that changed it. OP also keeps
// the clear flags it scans.

typedef struct {
    // The last list loaded, which stays encoded after MAINE's
    // HighScores_QueueSave.
    HIGH_SCORE_LIST first;
    bool cleared[CHARACTER_COUNT][HIGH_SCORE_RANK_COUNT];
    // Any character cleared any rank below Extra.
    bool extra_unlocked;
    // The character cleared Easy, Normal, Hard or Lunatic.
    bool extra_playable[CHARACTER_COUNT];
} HIGH_SCORES;

// The scratch list and clear flags of the running process.
extern const HIGH_SCORES *const g_HighScores;

// Loads GENSOU.SCR, with no write queued. A missing user file stays missing
// until a list changes.
RESULT HighScores_Load(void);
void HighScores_Free(void);

// Starts a process with cleared scratch and flags, as each original
// executable does; its kind selects the keys, checks, recreation and saving.
void HighScores_BeginProcess(PROGRAM_KIND program);
void HighScores_EndProcess(void);

// OP: scans every character's ranks up to its first recreation, which ends
// only that character's scan and keeps its later flags. Extra unlocks with
// any clear below Extra; a character's Extra is playable once it cleared
// any of those ranks.
void HighScores_ReadClearData(void);

// Decodes the list of a character and rank into first. OP checks the whole
// checksum, MAINE its low byte; on a failure, or a missing file, they
// recreate all twenty lists, leaving first the decoded last one, and return
// true. OP's recreation gives Extra lists stage 1 in every place, MAINE's
// the ranked stages. MAIN neither checks nor recreates, and keeps first when
// the file is missing. Recreation keeps the unused scratch byte; MAIN draws
// one key word, OP and MAINE two.
bool HighScores_LoadList(CHARACTER character, uint8_t rank);

// Returns the scratch list for a name entry to change; queue the write with
// HighScores_QueueSave.
HIGH_SCORES *HighScores_Edit(void);

// MAIN and MAINE: encodes the loaded list into the file now, drawing its
// keys, and queues a write for the next HighScores_FlushSaves. MAIN decodes
// it again; MAINE rekeys all twenty lists with 42 draws and leaves first
// holding the encoded last list.
void HighScores_QueueSave(void);

// MAINE: marks the loaded list cleared without continues.
void HighScores_MarkClear(void);

// Writes GENSOU.SCR to the user files when it changed since the last write.
RESULT HighScores_FlushSaves(void);

// MAIN: loads the first place's score digits of a character and rank.
void HighScores_LoadTop(
    CHARACTER character, uint8_t rank, uint8_t out[HIGH_SCORE_DIGITS]);

// MAIN: with turbo, enters the score as a ranked Continue entry into the
// list that HighScores_LoadTop loaded, without loading it again, and saves
// it. The Extra Stage enters stage 1.
void HighScores_SaveContinue(
    CHARACTER character, uint8_t rank, STAGE stage, bool turbo,
    const uint8_t digits[HIGH_SCORE_DIGITS]);
