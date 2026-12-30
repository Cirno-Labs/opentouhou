#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads and writes original-format replay files and their menu summaries.
// Owns unpacked payloads and indexes their stage input and sample streams.

#define REPLAY_STAGE_SLOTS 8
#define REPLAY_STAGE_RECORD_SIZE 0x90
#define REPLAY_INPUT_SIZE 6

// Holds a stage's initial score and borrowed views into REPLAY_FILE.body.
typedef struct {
    uint16_t rng_seed;
    int32_t score; // units of ten points
    int32_t score_digit;
    const uint8_t *record;
    const uint8_t *inputs;
    size_t data_size;
    int32_t input_count;
    const uint8_t *fps;
    int32_t fps_count;
} REPLAY_STAGE;

typedef struct {
    uint8_t header[0x16]; // bytes between the version and packed sizes
    char name[25]; // UTF-8, from up to eight CP932 bytes
    int64_t date; // seconds since 1970
    int32_t score; // units of ten points
    int32_t score_digit;
    float slowdown;
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    int32_t last_stage;
    uint32_t config_flags;
    uint8_t *body;
    size_t body_size;
    REPLAY_STAGE stages[REPLAY_STAGE_SLOTS];
} REPLAY_FILE;

typedef struct {
    char name[25];
    int64_t date;
    int32_t score;
    int32_t score_digit;
    float slowdown;
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    int32_t last_stage;
    bool stages[REPLAY_STAGE_SLOTS];
    int32_t stage_scores[REPLAY_STAGE_SLOTS];
    int32_t stage_score_digits[REPLAY_STAGE_SLOTS];
} REPLAY_SUMMARY;

// Reads a t11r version4 file and allocates *out. Leaves *out nullptr on
// failure, including malformed headers, payloads and stage streams.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Releases a loaded file. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills the menu summary, with the score at the end of each held stage.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Writes the payload with file's metadata and new USER information and
// comment sections. Preserves opaque payload bytes. Formats the supplied
// date in local time outside ticks; never samples a clock.
RESULT Replay_Write(WRITER *writer, const REPLAY_FILE *file);
