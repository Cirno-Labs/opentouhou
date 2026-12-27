#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads, writes and records original-format replays ("t95r" version 1),
// each of one scene, and plays them back into the scene.

// Counts the bytes of the record at the start of a replay's body, and of
// each input record after it.
#define REPLAY_RECORD_SIZE 0xf8
#define REPLAY_INPUT_SIZE 6

// Counts the CP932 bytes of the name that a save stores.
#define REPLAY_NAME_SIZE 8
// Holds that name in UTF-8: up to three bytes per CP932 byte, and the
// terminator.
#define REPLAY_NAME_UTF8_SIZE (REPLAY_NAME_SIZE * 3 + 1)

// Holds a replay file as read, or as Replay_Save writes it.
typedef struct {
    char name[REPLAY_NAME_UTF8_SIZE]; // decoded from the CP932 bytes
    uint32_t date; // seconds since 1970
    int32_t score;
    float slowdown; // percent
    // Hold the replay's scene: its level, from 0 with 10 for Extra, and
    // the scene in it, from 0.
    int32_t level;
    int32_t scene;
    uint16_t rng_seed;
    // Holds the unpacked body: the record, then the input records, then
    // the frame rate samples.
    uint8_t *body;
    size_t body_size;
    // Point into body at the input records of REPLAY_INPUT_SIZE and at the
    // frame rate samples: the rate of every 30th calc, from the first.
    const uint8_t *inputs;
    int32_t input_count;
    const uint8_t *fps;
    int32_t fps_count;
} REPLAY_FILE;

// Holds what the replay menus show of a replay.
typedef struct {
    char name[REPLAY_NAME_UTF8_SIZE]; // as in REPLAY_FILE
    uint32_t date; // seconds since 1970
    int32_t score;
    float slowdown; // percent
    int32_t level; // from 0, with 10 for Extra
    int32_t scene; // from 0
} REPLAY_SUMMARY;

// Holds what a save of the result or failed menu stores in the replay.
typedef struct {
    const char *name; // UTF-8, at most eight CP932 bytes
    uint32_t date; // seconds since 1970
    float slowdown; // percent
} REPLAY_SAVE_INFO;

// Reads, decrypts and unpacks an original-format replay. Allocates *out
// on success; leaves it nullptr on failure. Reports failure for another
// magic or version, and for sizes that reach past the data.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Releases a file returned by Replay_Load. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills out from file.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Writes file as an original-format replay, from its body. Reports
// failure for a body shorter than its record.
RESULT Replay_Write(WRITER *writer, const REPLAY_FILE *file);

// Picks the replay that the next scenes play, by its path in ReplayFiles,
// or none, nullptr, for them to record.
void Replay_Select(const char *path);

// Starts recording the scene, or playing the picked replay, as the
// scene's load begins, and ends the replay before. Playback seeds the RNG
// and sets the session's scene from the replay; recording keeps the seed
// and the scene. Playback fails without the replay kept.
RESULT Replay_Register(void);

// Starts taking the scene's inputs, from the calc that it is called in,
// as the scene's load ends. Does nothing without a replay.
RESULT Replay_StartInputs(void);

// Returns whether a replay plays.
bool Replay_IsPlaying(void);

// Writes the recording to writer with info and the session's score.
// Writes nothing without a recording.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Ends the recording, without saving it, or the playback.
void Replay_Discard(void);
