#pragma once

// The save files: the high score lists REYHIES.DAT to REYHILU.DAT, one per
// difficulty, read from the user folder or else imported from the original.

#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/vfs.h"

#define HIGH_SCORE_LIST_SIZE 10
#define HIGH_SCORE_LIST_COUNT 4
#define SCORE_NAME_SIZE 65
#define SCORE_FILE_SIZE 247

// Names the stage values that mark a cleared run in a high score.
typedef enum {
    SCORE_STAGE_MAKAI_CLEAR = 50,
    SCORE_STAGE_JIGOKU_CLEAR = 60,
} SCORE_STAGE;

typedef struct {
    char name[SCORE_NAME_SIZE];
    char route[9];
    int32_t score;
    int16_t stage;
} HIGH_SCORE;

typedef struct {
    HIGH_SCORE entries[HIGH_SCORE_LIST_SIZE];
} HIGH_SCORE_LIST;

// The state of a difficulty's user file.
typedef enum {
    // Holds the list.
    HIGH_SCORE_FILE_SAVED,
    // Missing, or behind a change of the list.
    HIGH_SCORE_FILE_UNSAVED,
    // Failed to load; never written.
    HIGH_SCORE_FILE_BROKEN,
} HIGH_SCORE_FILE;

typedef struct {
    HIGH_SCORE_LIST lists[HIGH_SCORE_LIST_COUNT];
    HIGH_SCORE_FILE files[HIGH_SCORE_LIST_COUNT];
} HIGH_SCORES;

// Inserts entry before equal scores and returns its place, or
// HIGH_SCORE_LIST_SIZE when it does not qualify. The name must encode to
// sixteen CP932 bytes.
int32_t Saves_InsertHighScore(HIGH_SCORE_LIST *list, const HIGH_SCORE *entry);

// Loads each difficulty from user_files, else original_files, else defaults;
// never writes original_files. A list without a user file is unsaved; an
// invalid user file is reported and broken.
RESULT Saves_LoadHighScores(
    VFS *original_files, VFS *user_files, HIGH_SCORES *out);

// Writes the unsaved lists to user_files atomically, marking them saved even
// on failure.
RESULT Saves_SaveHighScores(VFS *user_files, HIGH_SCORES *high_scores);
