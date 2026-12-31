#pragma once

#include "th11/player/movement.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads and writes original-format replay files and their menu summaries.
// Owns unpacked payloads, recording segments and the native runtime chains.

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

typedef struct {
    bool valid;
    int32_t year; // local tm_year % 100
    int32_t month;
    int32_t day;
    int32_t hour;
    int32_t minute;
} REPLAY_CALENDAR;

typedef struct {
    const char *name; // UTF-8, at most eight CP932 bytes
    bool continued;
    const REPLAY_CALENDAR *calendar;
} REPLAY_SAVE_INFO;

#define REPLAY_CONFIG_SIZE 0x3c

typedef enum {
    REPLAY_RECORD = 0,
    REPLAY_PLAY = 1,
} REPLAY_MODE;

typedef struct {
    const uint32_t *flags; // live Game flags; 0x04 gates pacing and drawing
    uint8_t *config; // exactly 60 actual Game settings bytes
    const uint32_t
        *input_flags; // live runtime preferences; 0x200 enables auto-focus
    void (*continue_menu)(void);
} REPLAY_GAME;

typedef struct {
    bool active;
    REPLAY_MODE mode;
    int32_t stage;
    int32_t frame;
    uint8_t fps;
    int64_t date;
    int32_t last_stage;
    bool practice;
    bool saved;
    int32_t character;
    int32_t partner;
    int32_t difficulty;
    float slowdown;
} REPLAY;

extern const REPLAY *const g_Replay;

// Converts a timestamp to local calendar fields outside ticks.
// Clears out when the timestamp cannot be represented.
void Replay_GetCalendar(int64_t date, REPLAY_CALENDAR *out);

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

// Borrows a complete live Game view and creates the owner or prepares its
// next stage. Playback reads the existing cache by path and restores settings.
// First recording snapshots Session counters and writes its stage keys;
// subsequent records start blank. new_run marks the native new-run bit.
// Invalid mode, view, stage or file leaves the active owner unchanged.
RESULT Replay_Register(
    REPLAY_MODE mode, const char *path, const REPLAY_GAME *game, bool new_run);

// Borrows every reference until detached with nullptr. Invalid views leave
// the binding unchanged; detaching retains all replay and Session state.
RESULT Replay_SetGame(const REPLAY_GAME *game);

// Disables all replay chains and snapshots or restores actual Movement.
// Requires a created Movement and the current Session stage's record.
// new_run retains initial counters; a subsequent blank record stays blank.
// When false, snapshots current Session counters before storing Movement.
RESULT Replay_StartStage(PLAYER_MOVEMENT *movement, bool new_run);

void Replay_SetPaused(bool paused);
void Replay_EnableAuxiliary(void);
void Replay_StopRecording(void);

// Stores a caller-sampled timestamp and completion marker without host reads.
void Replay_PrepareSave(int64_t date, int32_t completion);

// Retains buffers and the native first-save state even after write failure.
// Uses supplied calendar fields without host reads. A null calendar converts
// the prepared timestamp outside ticks.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Removes all chains and releases owned storage. Accepts repeated calls
// and deletion through Chain_Shutdown.
void Replay_Discard(void);
