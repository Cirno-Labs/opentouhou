#pragma once

#include "replay/bot/bot.h"
#include "replay/recorder/game.h"
#include "replay/recorder/plan.h"

#include "core/base/result.h"

#include <stdint.h>

// Holds the live run that a plan's steps play in turn: the game, the bot,
// the start values and the script of every frame's presses from boot.
// Games and steps see it only through these functions.

// Names the game's directory and the file that `save` writes.
typedef struct {
    const char *data;
    const char *out;
} RECORDER_SESSION_FILES;

// Creates a session of game on files and loads the game.
RESULT RecorderSession_Create(
    const RECORDER_GAME *game, const BOT *bot,
    const RECORDER_SESSION_FILES *files, RECORDER_SESSION **out);

// Unloads the game and frees s.
void RecorderSession_Destroy(RECORDER_SESSION *s);

const RECORDER_GAME *RecorderSession_GetGame(const RECORDER_SESSION *s);
const BOT *RecorderSession_GetBot(const RECORDER_SESSION *s);

// Returns the file that `save` writes.
const char *RecorderSession_GetOutPath(const RECORDER_SESSION *s);

// Returns the frames played from boot.
int32_t RecorderSession_GetFrame(const RECORDER_SESSION *s);

// Returns the presses of every frame from boot, a mask of schema action
// indices each, and their number in count.
const uint32_t *RecorderSession_GetPresses(
    const RECORDER_SESSION *s, int32_t *count);

// Returns the frame where the run starts, from which `save replay` saves.
int32_t RecorderSession_GetRunStart(const RECORDER_SESSION *s);

// Marks the current frame as the run's start.
void RecorderSession_MarkRunStart(RECORDER_SESSION *s);

// Serves size bytes of data at path among the game's user files, and
// loads the game again with them. Only before the first frame: fails once
// a frame has played. data must outlive s.
RESULT RecorderSession_AddFile(
    RECORDER_SESSION *s, const char *path, const void *data, size_t size);

// Sets a start field of the game's harness to value, in place of a value
// that it had. The game applies the start values as its run starts.
void RecorderSession_SetStart(RECORDER_SESSION *s, START_VALUE value);

// Returns the start values, ordered by field, and their number in count.
const START_VALUE *RecorderSession_GetStarts(
    const RECORDER_SESSION *s, size_t *count);

// Plays a frame with presses held and keeps it in the script. Returns false
// when the game quit.
bool RecorderSession_Step(RECORDER_SESSION *s, uint32_t presses);

// Plays n frames with presses held.
void RecorderSession_StepN(RECORDER_SESSION *s, uint32_t presses, int32_t n);

// Holds presses for hold frames, then nothing for wait frames.
void RecorderSession_Tap(
    RECORDER_SESSION *s, uint32_t presses, int32_t hold, int32_t wait);

// Plays nothing up to the frame from boot, then holds presses for two
// frames.
void RecorderSession_TapAt(
    RECORDER_SESSION *s, int32_t frame, uint32_t presses);

// Returns true once the game's state meets goal.
bool RecorderSession_Reached(
    const RECORDER_SESSION *s, const RECORDER_GOAL *goal);

// Plays the script from boot again in a fresh game, with its files opened
// anew, since a game may mount files at each boot that only closing them
// unmounts.
RESULT RecorderSession_Replay(RECORDER_SESSION *s);
