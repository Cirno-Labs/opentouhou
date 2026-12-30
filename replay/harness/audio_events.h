#pragma once

#include "core/base/arena.h"
#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads and writes audio.txt of a case: what the game asked of its sound,
// frame by frame. It holds the requests, never what plays.

// Lists what a game asks of its sound: a sound effect, or a change to its
// music.
typedef enum {
    AUDIO_EVENT_EFFECT,
    // Stops a sound effect that plays.
    AUDIO_EVENT_EFFECT_STOP,
    AUDIO_EVENT_MUSIC_PLAY,
    AUDIO_EVENT_MUSIC_STOP,
    AUDIO_EVENT_MUSIC_FADE,
    AUDIO_EVENT_MUSIC_PAUSE,
    AUDIO_EVENT_MUSIC_RESUME,
    // Fade the music in from silence, down by a step, or back up.
    AUDIO_EVENT_MUSIC_FADE_IN,
    AUDIO_EVENT_MUSIC_FADE_DOWN,
    AUDIO_EVENT_MUSIC_FADE_UP,
    AUDIO_EVENT_KIND_COUNT,
} AUDIO_EVENT_KIND;

#define AUDIO_TRACK_SIZE 32

typedef struct {
    uint32_t frame;
    AUDIO_EVENT_KIND kind;
    // Holds the sound effect's id for EFFECT and EFFECT_STOP, the fade's
    // length in frames for the fades, and 0 otherwise.
    int32_t arg;
    // Holds the track for MUSIC_PLAY (AudioEvents_TrackName), "" otherwise.
    char track[AUDIO_TRACK_SIZE];
} AUDIO_EVENT;

// Holds the longest line that AudioEvents_Format writes, with its
// terminator.
#define AUDIO_EVENT_LINE_SIZE 64

// Holds the most events that an AUDIO_QUEUE keeps.
#define AUDIO_QUEUE_SIZE 64

// Keeps a port's audio events until the driver takes them.
typedef struct {
    AUDIO_EVENT events[AUDIO_QUEUE_SIZE];
    size_t count;
} AUDIO_QUEUE;

// Writes a game's path of a track, such as "bgm/th07_13b.mid", as its file
// name, lowercase and without its extension: "th07_13b". A name too long
// for out is cut short.
void AudioEvents_TrackName(const char *path, char out[AUDIO_TRACK_SIZE]);

// Writes event as its line of audio.txt, without the line break, and
// returns its length. A line too long for out is cut short.
size_t AudioEvents_Format(const AUDIO_EVENT *event, char *out, size_t size);

// Writes events as audio.txt, one line each, in the order of events.
void AudioEvents_Write(WRITER *out, const AUDIO_EVENT *events, size_t count);

// Reads audio.txt into *events, from arena, and sets *count. Reports
// failure for a bad line and for frames that go down.
RESULT AudioEvents_Read(
    READER *in, ARENA *arena, AUDIO_EVENT **events, size_t *count);

// Appends an event of kind with arg and track, or "" for nullptr, to
// queue. Logs a warning and drops the event when queue is full.
void AudioQueue_Add(
    AUDIO_QUEUE *queue, AUDIO_EVENT_KIND kind, int32_t arg, const char *track);

// Moves the oldest events of queue into out, at most max, and returns
// their count.
size_t AudioQueue_Take(AUDIO_QUEUE *queue, AUDIO_EVENT *out, size_t max);
