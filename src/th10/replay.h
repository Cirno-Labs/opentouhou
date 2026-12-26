#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads, writes and records original-format replays ("t10r" version 5),
// and plays them back into the game.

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
    // Points at the stage's input records of REPLAY_INPUT_SIZE, with the
    // frame rate samples after them.
    const uint8_t *inputs;
    size_t data_size;
    int32_t input_count;
    // Hold the frame rate samples after the counted inputs, none when they
    // start past the data: the rate of every 30th calc, from the first.
    const uint8_t *fps;
    int32_t fps_count;
} REPLAY_STAGE;

// Draws the faith gauge by the player too: a flag of the original's
// configuration, which the port's own configuration lacks.
#define REPLAY_CONFIG_PLAYER_FAITH_GAUGE 0x80u

// Holds a replay file as read, or as Replay_Save writes it.
typedef struct {
    // Holds the plain header bytes between the version and the sizes, as
    // read.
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
    // Holds the flags of the configuration that the replay was recorded
    // with, among them REPLAY_CONFIG_PLAYER_FAITH_GAUGE.
    uint32_t config_flags;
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
    // of each stage held.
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
// magic or version, and for sizes or stage records that reach past the
// data.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Releases a file returned by Replay_Load. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills out from file.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Writes file as an original-format replay, from its header and body.
// Reports failure for a body shorter than the summary or a name that is
// not CP932 text.
RESULT Replay_Write(WRITER *writer, const REPLAY_FILE *file);

// Starts recording or playback, or sets up the next stage of the active
// session. Playback reads path, kept by ReplayFiles, on the first
// registration, and fails without it or without the stage.
RESULT Replay_Register(REPLAY_MODE mode, const char *path);

// Starts the stage's inputs, as its first calc starts. Does nothing
// without a session.
void Replay_StartStage(void);

// Runs one replay calc outside the chain, for the calc between a cleared
// stage's end and the next stage's first. Does nothing without a session.
void Replay_Step(void);

// Raised as Replay_StartStage starts, before recording keeps the stage's
// state; data is nullptr.
#define REPLAY_EVENT_STAGE_START "replay/stage_start"

// Puts the state of the session's stage in file into the game, as
// playback does at the stage's first calc, and leaves recording on. Does
// nothing when file lacks the stage.
void Replay_PutStage(const REPLAY_FILE *file);

// Returns whether playback played every input of its stage; false without
// playback.
bool Replay_HasPlayedStage(void);

// Returns whether the played replay's configuration draws the faith gauge
// by the player. False without playback.
bool Replay_ShowsPlayerFaithGauge(void);

// Writes the recording to writer with info, the session's score and each
// stage's inputs. Writes nothing without a recording.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Stops adding inputs to the recording, which Replay_Save can still write
// until Replay_Discard. Does nothing without a recording.
void Replay_StopRecording(void);

// Ends the recording, without saving it, or the playback.
void Replay_Discard(void);
