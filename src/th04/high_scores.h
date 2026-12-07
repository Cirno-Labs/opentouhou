#pragma once

// The high scores: GENSOU.SCR, ten encoded sections that each process loads
// and saves in its scratch buffers as the original does, and the clear masks
// that OP reads.

#include "th04/session.h"

#include "core/vfs.h"

#define HIGH_SCORES_RANKS 5
#define HIGH_SCORES_PLACES 10
#define HIGH_SCORES_NAME_LENGTH 8
#define HIGH_SCORES_NO_ENTRY 255
#define HIGH_SCORES_SECTION_SIZE 196

typedef struct {
    uint8_t keys[2];
    uint16_t checksum;
    uint8_t names[HIGH_SCORES_PLACES][HIGH_SCORES_NAME_LENGTH + 1];
    uint8_t scores[HIGH_SCORES_PLACES][8];
    uint8_t cleared;
    uint8_t reserved;
    uint8_t stages[HIGH_SCORES_PLACES];
    uint8_t unused[HIGH_SCORES_PLACES];
} HIGH_SCORE_SECTION;

typedef struct {
    HIGH_SCORE_SECTION first;
    HIGH_SCORE_SECTION second;
    uint8_t cleared[CHARACTER_COUNT][HIGH_SCORES_RANKS];
    uint8_t extra_unlocked;
} HIGH_SCORES;

// Exposes the process scratch buffers and OP's retained clear masks. Scores
// and names contain stored gaiji bytes. SaveSection leaves first encoded;
// LoadSection restores editable data. OP recreation also transforms second.
extern const HIGH_SCORES *const g_HighScores;

// Reads the user score file, or the original as an in-memory fallback when
// no user score file exists. Publishes nothing until an actual mutation.
// Treats files shorter than 1960 bytes as missing; retains trailing bytes.
// Borrows user_files until Shutdown. Never writes original_files.
RESULT HighScores_Init(VFS *original_files, VFS *user_files);
void HighScores_Shutdown(void);

// Clears process scratch and clear masks without drawing or resetting RNG.
// Retains the application file snapshot. Selects OP, MAIN or MAINE behavior.
void HighScores_BeginProcess(PROGRAM_KIND program);
void HighScores_EndProcess(void);

// Loads both OP ranking columns. Checks the complete first checksum WORD
// and the low byte of the second. Recreates all ten sections on failure.
RESULT HighScores_LoadRanking(uint8_t rank, bool *recreated);

// Copies a name from OP's current ranking scratch through its first NUL,
// including any continuation into later packed fields. Excludes the NUL
// from length. Reports failure if the section ends first and leaves length
// and out[0] zero. Reads scratch without decoding, file access or RNG draws.
RESULT HighScores_GetRankingName(
    CHARACTER character, uint8_t place, uint8_t out[HIGH_SCORES_SECTION_SIZE],
    size_t *length);

// Copies a packed NUL-terminated name from the selected decoded MAIN/MAINE
// section. Excludes the NUL from length and fails at the section end, leaving
// length and out[0] zero. Performs no file access, decoding or RNG draws.
RESULT HighScores_GetSectionName(
    uint8_t place, uint8_t out[HIGH_SCORES_SECTION_SIZE], size_t *length);

// Scans OP ranks until recreation, retaining accepted masks and the Extra
// marker. Easy contributes no Extra bits; character selection uses ranks 1..3.
RESULT HighScores_ReadClearData(void);

// Loads one MAIN/MAINE section, or recreates all ten. Preserves unused scratch
// bytes on recreation. MAIN draws one key word, OP/MAINE draw two low bytes.
RESULT HighScores_LoadSection(
    CHARACTER character, uint8_t rank, bool *recreated);

// Saves the last selection. MAIN writes one section; MAINE rekeys all ten
// with 22 RNG draws and leaves first as encoded section 9. A write failure
// retains scratch and consumed RNG, then blocks further work until Shutdown.
RESULT HighScores_SaveSection(void);

// Inserts before equal scores, comparing stored digits after signed gaiji
// subtraction. Shifts only eight name bytes, preserving row terminators.
// Returns 255 without mutation when the score is below the last place.
// Requires a selected MAIN or MAINE section.
uint8_t HighScores_InsertScore(
    const uint8_t digits[8], STAGE stage, END_SEQUENCE end);
void HighScores_SetName(uint8_t place, uint8_t index, uint8_t glyph);

// Accumulates the shot bit in MAINE's selected section, replacing masks >3.
void HighScores_MarkCleared(SHOT_TYPE shot);

// Loads the first place's score digits of a character and rank in MAIN.
RESULT HighScores_LoadTop(CHARACTER character, uint8_t rank, uint8_t out[8]);

// Loads even without turbo. Writes a ranked Continue name before gameplay
// resets resources. Extra Continue entries use the stage-one marker.
RESULT HighScores_SaveContinue(
    CHARACTER character, uint8_t rank, STAGE stage, bool turbo,
    const uint8_t digits[8]);
