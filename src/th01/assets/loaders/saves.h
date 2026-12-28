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
#define HIGH_SCORE_NO_ENTRY 255

// The stored default name and route marks, shown through strings.
#define SCORE_DEFAULT_NAME "東方★靈異伝　　"
#define SCORE_ROUTE_SHRINE "社"
#define SCORE_ROUTE_MAKAI "魔"
#define SCORE_ROUTE_JIGOKU "地"
#define SCORE_ROUTE_CLEAR "完"
#define SCORE_ROUTE_NONE "無"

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
    // The file holds the list as it is now.
    HIGH_SCORE_FILE_SAVED,
    // The file is missing or older than the list.
    HIGH_SCORE_FILE_UNSAVED,
    // The file failed to load and is never written.
    HIGH_SCORE_FILE_BROKEN,
} HIGH_SCORE_FILE_STATE;

typedef struct {
    HIGH_SCORE_LIST lists[HIGH_SCORE_LIST_COUNT];
    HIGH_SCORE_FILE_STATE file_states[HIGH_SCORE_LIST_COUNT];
} HIGH_SCORES;

// Inserts entry before equal scores and returns its place, or
// HIGH_SCORE_NO_ENTRY without change if it misses. Its name encodes to 16
// CP932 bytes.
uint8_t Saves_InsertHighScore(HIGH_SCORE_LIST *list, const HIGH_SCORE *entry);

// Loads each difficulty from user_files, else original_files, else defaults. A
// missing user file leaves the list unsaved, and an invalid one marks it
// broken.
RESULT Saves_LoadHighScores(
    VFS *original_files, VFS *user_files, HIGH_SCORES *out);

// Writes the unsaved lists to user_files atomically.
RESULT Saves_SaveHighScores(VFS *user_files, const HIGH_SCORES *high_scores);
