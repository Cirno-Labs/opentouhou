#pragma once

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

typedef struct {
    HIGH_SCORE_LIST lists[HIGH_SCORE_LIST_COUNT];
    bool pending[HIGH_SCORE_LIST_COUNT];
    bool writable[HIGH_SCORE_LIST_COUNT];
    VFS *user_files;
} HIGH_SCORES;

// Inserts entry before equal scores and returns its place, or
// HIGH_SCORE_LIST_SIZE when it does not qualify. The name must encode to
// sixteen CP932 bytes.
int32_t ScoreData_Insert(HIGH_SCORE_LIST *list, const HIGH_SCORE *entry);

// Loads each difficulty from user_files, else original, else defaults; never
// writes original. An invalid user file is reported and kept unwritten.
RESULT ScoreData_Load(VFS *original, VFS *user_files, HIGH_SCORES *out);

// Queues a difficulty for ScoreData_WriteSaves.
void ScoreData_Queue(HIGH_SCORES *high_scores, int32_t difficulty);

// Writes the queued lists to user_files atomically, clearing the queue even
// on failure.
RESULT ScoreData_WriteSaves(HIGH_SCORES *high_scores);
