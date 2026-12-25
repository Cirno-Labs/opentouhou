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
    // Hold the stage's data, its input records of REPLAY_INPUT_SIZE and the
    // frame rate samples after them, and the inputs that the record counts,
    // which can be more than the data holds: the original's save adds the
    // count to the one saved before, so a run saved twice counts its
    // inputs twice, and its playback reads on past the data.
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

// Starts recording or playback, or sets up the next stage of the active
// session. Clears the play buttons. Recording keeps the state of the new
// stage: the stage number and the gameplay RNG's seed, whose count of
// generated values restarts. Playback reads path, kept by ReplayFiles, on
// the first registration, and fails without it or without the stage; it
// puts the stage's state into the game: the replay's character, shot type
// and difficulty, the RNG's seed with a new count, and the stage's score,
// power, faith and its gauge, lives, rank, continues and the extends that
// the score gave.
RESULT Replay_Register(REPLAY_MODE mode, const char *path);

// Starts the stage's inputs, as its first calc starts. Recording keeps the
// game's counters in the stage and records from that calc on: at priority
// 11, each calc's play buttons, which it takes from the live ones, and
// every 30 calcs the frame rate. Playback sets the play buttons at
// priority 11 to each recorded calc's, then to none once they run out,
// and from then on shows the recorded frame rate; while skip is held it
// runs 4 calcs a frame. Does nothing without a session.
void Replay_StartStage(void);

// Runs the priority 11 calc once outside the chain, for the calc that the
// original runs between a cleared stage's end and the next stage's first:
// recording takes a calc's buttons, playback plays one input. Does nothing
// without a session.
void Replay_Step(void);

// Raised as Replay_StartStage starts, before recording keeps the stage's
// state; data is nullptr.
#define REPLAY_EVENT_STAGE_START "replay/stage_start"

// Puts the state of the session's stage in file into the game, as
// playback does at the stage's first calc, and leaves recording on: the
// player's place, its history, options and focus, and the stage's state
// that playback puts at registration: the RNG's seed with a new count, the
// score, power, faith and its gauge, lives, rank, continues and the extends
// that the score gave. Does nothing when file lacks the stage.
void Replay_PutStage(const REPLAY_FILE *file);

// Returns whether playback played every input of its stage; false without
// playback.
bool Replay_HasPlayedStage(void);

// Returns whether the configuration that the played replay was recorded
// with draws the faith gauge by the player: the stage that starts
// playback takes the replay's configuration in place of the game's
// (0x00429264), and the later stages take the game's back. False without
// playback.
bool Replay_ShowsPlayerFaithGauge(void);

// Writes the recording to writer with info, the session's score and, in
// each stage, its inputs. As the original does, each save adds the
// stages' input counts to those that the stage records already hold, so
// a second save of one recording reads past its inputs. Writes nothing
// without a recording. Leaves writer open and the recording running.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Stops adding inputs to the recording, which Replay_Save can still write
// until Replay_Discard. Does nothing without a recording.
void Replay_StopRecording(void);

// Ends the recording, without saving it, or the playback.
void Replay_Discard(void);
