#pragma once

#include "th11/player/movement.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads, writes and records th11's replays ("t11r" version 4), and plays
// them back into the game.

// Counts the stage numbers a replay indexes its stages by: 1 to 6 and
// Extra, 7, with 0 for the debug stage.
#define REPLAY_STAGE_SLOTS 8

// Counts the bytes of a stage record and of each input record after it.
#define REPLAY_STAGE_RECORD_SIZE 0x90
#define REPLAY_INPUT_SIZE 6

// Holds a stage of a replay: the game's state at its start, then its input
// records. The pointers point into the body of the REPLAY_FILE.
typedef struct {
    uint16_t rng_seed;
    int32_t score; // at the stage start, in units of ten points
    // The continues at the stage start, which the score shows as its last
    // digit.
    int32_t score_digit;
    const uint8_t *record; // REPLAY_STAGE_RECORD_SIZE bytes, as read
    // Points at the stage's input records of REPLAY_INPUT_SIZE, with the
    // frame rate samples after them.
    const uint8_t *inputs;
    // Counts the bytes of the inputs and the samples.
    size_t data_size;
    int32_t input_count;
    // Points at the frame rate samples: the rate of every 30th calc, from
    // the first.
    const uint8_t *fps;
    int32_t fps_count;
} REPLAY_STAGE;

// Holds a replay file as read, or as Replay_Save writes it.
typedef struct {
    // Holds the plain header bytes between the version and the sizes, as
    // read.
    uint8_t header[0x16];
    char name[25]; // UTF-8, decoded from up to eight CP932 bytes
    int64_t date; // seconds since 1970
    int32_t score; // in units of ten points
    int32_t score_digit; // the continues, as in REPLAY_STAGE
    float slowdown; // percent
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    // Holds the stage the run ended on, from 1 to 6, 7 for Extra, or 8
    // once the run cleared the game.
    int32_t last_stage;
    // Holds the flags of the configuration that the replay was recorded
    // with.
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
    int64_t date; // seconds since 1970
    int32_t score; // in units of ten points
    int32_t score_digit;
    float slowdown;
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    int32_t last_stage; // as in REPLAY_FILE
    bool stages[REPLAY_STAGE_SLOTS]; // whether each stage number is held
    // Hold the score, in units of ten points, at the end of each stage
    // held.
    int32_t stage_scores[REPLAY_STAGE_SLOTS];
    // Hold the continues at the end of each stage held.
    int32_t stage_score_digits[REPLAY_STAGE_SLOTS];
} REPLAY_SUMMARY;

// Holds a date in local time, as a replay's comment shows it.
typedef struct {
    bool valid; // false for a date that local time cannot show
    int32_t year; // the last two digits
    int32_t month;
    int32_t day;
    int32_t hour;
    int32_t minute;
} REPLAY_CALENDAR;

// Holds what the save row stores in a replay that it writes.
typedef struct {
    const char *name; // UTF-8, at most eight CP932 bytes
    // The run continued: the first save ends the stage's inputs with a
    // continue mark, which playback answers with the continue menu.
    bool continued;
    // The save's date, or nullptr to take it from Replay_PrepareSave.
    const REPLAY_CALENDAR *calendar;
} REPLAY_SAVE_INFO;

// Counts the bytes of the game configuration that a replay keeps.
#define REPLAY_CONFIG_SIZE 0x3c

typedef enum {
    REPLAY_RECORD = 0,
    REPLAY_PLAY = 1,
} REPLAY_MODE;

// Points at the parts of the game that a replay reads and writes.
typedef struct {
    // The game's flags. While flag 0x04 is set, playback neither skips
    // frames nor draws the frame rate.
    const uint32_t *flags;
    // The game's configuration, REPLAY_CONFIG_SIZE bytes, which recording
    // keeps and playback puts back.
    uint8_t *config;
    // The input preferences. Flag 0x200 turns on auto focus.
    const uint32_t *input_flags;
    // Opens the continue menu when playback reaches a continue mark.
    void (*continue_menu)(void);
} REPLAY_GAME;

typedef struct {
    bool active; // recording or playing back
    REPLAY_MODE mode;
    int32_t stage; // the stage number that runs, or -1 before it starts
    int32_t frame; // the stage's calcs so far
    uint8_t fps; // the frame rate sample that playback shows
    int64_t date; // seconds since 1970
    int32_t last_stage; // as in REPLAY_FILE
    bool practice;
    // Replay_Save has written the recording once.
    bool saved;
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    float slowdown;
} REPLAY;

extern const REPLAY *const g_Replay;

// Fills out with date, in seconds since 1970, in local time. Clears out
// when local time cannot show the date. Runs outside a tick.
void Replay_GetCalendar(int64_t date, REPLAY_CALENDAR *out);

// Reads, decrypts and unpacks a replay. Allocates *out on success; leaves
// it nullptr on failure. Reports failure for another magic or version,
// and for a header, body or stage that does not read whole.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Releases a file returned by Replay_Load. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills out from file, with the score at the end of each stage held.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Writes file as a replay, from its header and body, with new USER
// sections for the information and the comment. Reports failure for a
// player or difficulty out of range, and for a date that local time
// cannot show.
RESULT Replay_Write(WRITER *writer, const REPLAY_FILE *file);

// Starts recording or playback, or sets up the next stage of the active
// one, for run.stage of g_Session. Playback reads path, kept by
// ReplayFiles, on the first call and puts its configuration and choices
// into the game. new_run marks the stage as the start of a run. Adds the
// calc elements at priorities 11 and 27 and the draw element at 56. A
// failed start leaves no replay; a failed next stage leaves the active
// one as it was.
RESULT Replay_Register(
    REPLAY_MODE mode, const char *path, const REPLAY_GAME *game, bool new_run);

// Points the replay at game, or detaches it with nullptr; the replay and
// the session stay as they are. An incomplete game is a failure and
// changes nothing.
RESULT Replay_SetGame(const REPLAY_GAME *game);

// Starts the stage's inputs from frame 0, with the replay's elements
// paused and its auxiliary elements on again. Recording keeps the player's
// movement and, unless new_run is set, the session's counters; playback
// puts the movement back. Fails without an active replay, a created
// movement or the stage's record.
RESULT Replay_StartStage(PLAYER_MOVEMENT *movement, bool new_run);

// Raised as Replay_StartStage starts, before recording keeps the stage's
// state; data is its PLAYER_MOVEMENT.
#define REPLAY_EVENT_STAGE_START "replay/stage_start"

// Puts the state of the session's stage in file into the game and
// movement, as playback does at the stage's first calc, and leaves
// recording on. Does nothing when file lacks the stage.
void Replay_PutStage(const REPLAY_FILE *file, PLAYER_MOVEMENT *movement);

// Gives the REPLAY_STAGE_RECORD_SIZE bytes of record of the stage that a
// recording runs, which hold the spell card completion times. Returns
// nullptr without a recorded stage.
uint8_t *Replay_GetRecordingStage(void);

// Gives the record of the stage that a playback runs, or nullptr without a
// replayed stage.
const uint8_t *Replay_GetReplayedStage(void);

// Pauses or resumes the replay's inputs and frame skipping. The frame rate
// still draws while paused.
void Replay_SetPaused(bool paused);

// Runs the replay's inputs for one calc outside the chain, as the calc
// that loads a next stage does. Does nothing while they are paused or
// without a replay.
void Replay_Step(void);

// Turns the frame skipping and the frame rate drawing on or off, but not
// the inputs.
void Replay_SetAuxiliaryEnabled(bool enabled);

// Stops adding inputs to the recording, which Replay_Save can still write
// until Replay_Discard. Does nothing without a recording.
void Replay_StopRecording(void);

// Keeps date, in seconds since 1970, for the save, and the stage the run
// ended on: completion 1 or above marks a cleared game, else run.stage.
void Replay_PrepareSave(int64_t date, int32_t completion);

// Writes the recording to writer with info, the session's score and each
// stage's inputs. The recording stays for another save, even after a
// failure. Reports failure without a recording or with a name past eight
// CP932 bytes.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Ends the recording, without saving it, or the playback, and removes the
// elements. Safe to call again, and as the chain removes the elements.
void Replay_Discard(void);
