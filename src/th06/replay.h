#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Records and plays original-format replays. Playback reads the replay
// with Replay_Load. Playback restores each stage before gameplay starts and
// replaces its gameplay buttons at priority 5. Skippable dialogue restarts the
// calc chain at priority 16. Recording samples button changes at priority 15.
// Dates and frame-rate totals for saving come from outside the simulation.

typedef enum {
    REPLAY_RECORD = 0,
    REPLAY_PLAY = 1,
} REPLAY_MODE;

typedef struct {
    int32_t frame;
    uint16_t buttons;
} REPLAY_FRAME;

typedef struct {
    // Holds the score at the end of this stage. The next stage restores it.
    int32_t score;
    uint16_t rng_seed;
    uint16_t point_items_total;
    uint8_t power;
    uint8_t lives;
    uint8_t bombs;
    uint8_t rank;
    uint8_t power_item_combo;
    REPLAY_FRAME *frames;
    int32_t frame_count;
} REPLAY_STAGE;

typedef struct {
    uint8_t shot; // character * 2 + shot type
    uint8_t difficulty;
    char date[9];
    char name[25]; // UTF-8, decoded from eight CP932 bytes
    uint32_t score;
    float slowdown; // percent
    REPLAY_STAGE *stages[8]; // stages 1 through 7
} REPLAY_FILE;

// Holds what the replay menu shows of a replay and what starting it takes.
typedef struct {
    uint8_t shot; // character * 2 + shot type
    uint8_t difficulty;
    char date[9];
    char name[25]; // UTF-8
    uint32_t score;
    float slowdown;
    bool stages[8]; // whether stages 1 to 7 are present
    int32_t stage_scores[8]; // the score at the end of each present stage
    // Hold the lives and bombs of the first stage present.
    uint8_t lives;
    uint8_t bombs;
} REPLAY_SUMMARY;

typedef struct {
    const char *name;
    const char *date; // MM/DD/YY
    float achieved_frames;
    float expected_frames;
} REPLAY_SAVE_INFO;

// Reads, decrypts and validates an original-format replay. Allocates *out
// on success; leaves it nullptr on failure. Keeps terminal entries after
// the first end marker because stage finalization can run twice.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Releases a file returned by Replay_Load. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills out from file.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Stores the name, date and slowdown of info in file, the slowdown as a
// percent from 0 to 100. Reports failure, and leaves file as it was, when
// the name or date is missing, the date is not eight ASCII bytes, or the
// name is longer than eight CP932 bytes. th07 has no counterpart: its save
// info carries the slowdown itself, where th06's carries the achieved and
// expected frames that this turns into the slowdown.
RESULT Replay_Prepare(const REPLAY_SAVE_INFO *info, REPLAY_FILE *file);

// Writes file as an original-format replay. Stores the four random bytes
// in the header, then the checksum, and encrypts the body with a key that
// starts at random[0]. Reports failure when the name is longer than eight
// CP932 bytes.
RESULT Replay_Write(
    WRITER *writer, const REPLAY_FILE *file, const uint8_t random[4]);

// Starts recording or playback, or initializes the next stage of the
// active session. Playback loads path on the first registration.
RESULT Replay_Register(REPLAY_MODE mode, const char *path);

// Appends the stage's terminal entries in recording and playback.
void Replay_EndStage(void);

// Finalizes and writes the recording, then releases the session. A
// playback session is released without writing. Leaves writer open.
// Invalid save metadata leaves the recording active. A write failure
// releases it after reporting failure. Draws four values from the gameplay
// RNG when writing a recording.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Releases the session without saving.
void Replay_Discard(void);
