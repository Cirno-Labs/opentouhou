#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads, writes and records original-format replays ("t10r" version 5): a
// plain header, a body packed with LZSS and encrypted twice (the run's
// summary, each stage's record and inputs), then "USER" text sections.

typedef enum {
    REPLAY_RECORD = 0,
    REPLAY_PLAY = 1,
} REPLAY_MODE;

// Counts the stage numbers a replay indexes its stages by: 1 to 6 and
// Extra, 7, with 0 unused.
#define REPLAY_STAGE_SLOTS 8

// Counts the bytes of a stage record and of each input record after it.
#define REPLAY_STAGE_RECORD_SIZE 0x1c4
#define REPLAY_INPUT_SIZE 6

// Holds a stage of a replay: the game's state at its start, then its input
// records. The fields point into the body of the REPLAY_FILE.
typedef struct {
    uint16_t rng_seed;
    int32_t score; // at the stage start, in units of ten points
    int32_t continues; // at the stage start
    const uint8_t *record; // REPLAY_STAGE_RECORD_SIZE bytes, as read
    const uint8_t *inputs; // input_count records of REPLAY_INPUT_SIZE
    int32_t input_count;
} REPLAY_STAGE;

// Holds a replay file as read, or as Replay_Save writes it.
typedef struct {
    // Holds the bytes of the plain header between the version and the
    // sizes, as read: the end of the packed data, recounted on write, and
    // the input capacity that the original stores, 0x100.
    uint8_t header[0x16];
    char name[25]; // UTF-8, decoded from up to eight CP932 bytes
    uint32_t date; // seconds since 1970
    int32_t score; // in units of ten points
    float slowdown; // percent
    int32_t character;
    int32_t shot_type;
    int32_t difficulty;
    // Holds the stage the run ended on, from 1 to 6, 7 for Extra, or 8
    // once the run cleared the game.
    int32_t last_stage;
    int32_t continues;
    // Holds the unpacked body: the summary and the stage records.
    uint8_t *body;
    size_t body_size;
    // Hold the stages by stage number; a stage the replay lacks has no
    // record.
    REPLAY_STAGE stages[REPLAY_STAGE_SLOTS];
} REPLAY_FILE;

// Holds what the replay menu shows of a replay.
typedef struct {
    char name[25]; // UTF-8
    uint32_t date; // seconds since 1970
    int32_t score; // in units of ten points
    float slowdown;
    int32_t character;
    int32_t shot_type;
    int32_t difficulty;
    int32_t last_stage; // as in REPLAY_FILE
    int32_t continues;
    bool stages[REPLAY_STAGE_SLOTS]; // whether each stage number is held
    // Hold the score, in units of ten points, and the continues at the end
    // of each stage held: those at the start of the next stage, or those
    // of the run after stage 6, Extra or the last stage held.
    int32_t stage_scores[REPLAY_STAGE_SLOTS];
    int32_t stage_continues[REPLAY_STAGE_SLOTS];
} REPLAY_SUMMARY;

// Holds what the game over's save row stores in a replay that it writes.
typedef struct {
    const char *name; // UTF-8, at most eight CP932 bytes
    uint32_t date; // seconds since 1970
    // Holds whether the run cleared the game or Extra, which the original
    // stores as stage 8.
    bool cleared;
    float slowdown; // percent
} REPLAY_SAVE_INFO;

// Reads, decrypts and unpacks an original-format replay. Allocates *out
// on success; leaves it nullptr on failure. Reports failure for another
// magic or version, as the original does, and for sizes or stage records
// that reach past the data. Indexes the stage records as the original
// does: all of them, but only six when the summary counts eight or more.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Releases a file returned by Replay_Load. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills out from file.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Writes file as an original-format replay: packs its body with
// Lzss_Encode, encrypts it with both passes, writes the plain header with
// the new sizes, then the two "USER" sections that the original writes:
// the run's info as text, made from the summary, and the comment notice.
// Reads only the header and the body. Reports failure for a body shorter
// than the summary or a name that is not CP932 text.
RESULT Replay_Write(WRITER *writer, const REPLAY_FILE *file);

// Starts recording, or keeps the state of a new stage of the active
// recording: the stage number and the gameplay RNG's seed, whose count of
// generated values restarts. The input records start with
// Replay_StartStage. Fails for playback, which is not ported yet.
RESULT Replay_Register(REPLAY_MODE mode, const char *path);

// Keeps the game's counters in the stage being recorded, as the stage's
// first calc starts, and records from that calc on: at priority 11, each
// calc's buttons, those that went down and those that came up, without
// the menu button and those above skip; every 30 calcs, the frame rate.
// Does nothing without a recording.
void Replay_StartStage(void);

// Writes the recording to writer with info, the session's score and, in
// each stage, its inputs. As the original does, each save adds the
// stages' input counts to those that the stage records already hold, so
// a second save of one recording reads past its inputs. Writes nothing
// without a recording. Leaves writer open and the recording running.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Ends the recording without saving it.
void Replay_Discard(void);
