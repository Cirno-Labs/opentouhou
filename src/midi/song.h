#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Holds a MIDI song: its events in tick order, its tempo map, its timebase
// and an optional loop. Readers such as smf.h build it.

// Is one MIDI message at a tick: a channel message, or a SysEx message with
// its leading 0xF0.
typedef struct {
    uint32_t tick;
    uint32_t size;
    const uint8_t *data;
} MIDI_EVENT;

// Is a tempo that takes effect at a tick.
typedef struct {
    uint32_t tick;
    uint32_t microseconds_per_quarter;
} MIDI_TEMPO;

// Is the loop of a finished song, by event position: the events of one tick
// can fall on both sides of a loop point.
typedef struct {
    // Is the tick the song jumps back to.
    uint32_t start_tick;
    // Is the index of the first event played after the jump.
    size_t start_event;
    // Is the tick at which the song jumps back.
    uint32_t end_tick;
    // Is the number of leading events played before the jump.
    size_t end_event;
    // Is set for MidiSong_SetRepeat: the jump also ends a fade and restores
    // full volume.
    bool restarts;
} MIDI_LOOP;

typedef struct MIDI_SONG MIDI_SONG;

// Is a loop start before every event.
#define MIDI_SONG_NO_EVENT UINT32_MAX

// Is the tempo of a song before its first tempo change: 120 beats per
// minute.
#define MIDI_DEFAULT_TEMPO 500000

// Creates an empty song with ticks_per_quarter ticks in a quarter note,
// which must be nonzero. MidiSong_Free releases it.
RESULT MidiSong_Create(
    uint16_t ticks_per_quarter, const ALLOCATOR *allocator, MIDI_SONG **out);

// Adds a copy of size bytes of data as an event at tick. size must be
// nonzero. Fails when the song is finished.
RESULT MidiSong_AddEvent(
    MIDI_SONG *song, uint32_t tick, const uint8_t *data, uint32_t size);

// Adds a tempo change at tick. microseconds_per_quarter must be nonzero.
// Fails when the song is finished.
RESULT MidiSong_AddTempo(
    MIDI_SONG *song, uint32_t tick, uint32_t microseconds_per_quarter);

// Makes the song jump back once it has played end_event: to right after
// start_event, or to tick 0 when start_event is MIDI_SONG_NO_EVENT. Events
// count from 0 in the order they were added. MidiSong_Finish fails unless
// the loop starts at an earlier tick than end_event.
void MidiSong_SetLoop(
    MIDI_SONG *song, uint32_t start_event, uint32_t end_event);

// Makes the song start over from tick 0 at full volume at end_tick, once
// every event has played. MidiSong_Finish fails when end_tick is 0.
void MidiSong_SetRepeat(MIDI_SONG *song, uint32_t end_tick);

// Makes the song jump back to start_tick on reaching end_tick. The jump
// skips the events at end_tick and plays every event at start_tick.
// MidiSong_Finish fails unless start_tick is before end_tick.
void MidiSong_SetLoopTicks(
    MIDI_SONG *song, uint32_t start_tick, uint32_t end_tick);

// Sorts the events and the tempo changes by tick, keeping the order they
// were added in within a tick. The song is read only after this.
RESULT MidiSong_Finish(MIDI_SONG *song);

// Releases the song. Accepts nullptr.
void MidiSong_Free(MIDI_SONG *song);

// Returns the events of a finished song and sets *count to their number.
const MIDI_EVENT *MidiSong_GetEvents(const MIDI_SONG *song, size_t *count);

// Returns the tempo changes of a finished song and sets *count to their
// number.
const MIDI_TEMPO *MidiSong_GetTempos(const MIDI_SONG *song, size_t *count);

// Returns the tempo in effect at tick, counting a change at tick.
uint32_t MidiSong_GetTempoAt(const MIDI_SONG *song, uint32_t tick);

uint16_t MidiSong_GetTicksPerQuarter(const MIDI_SONG *song);

// Returns whether a finished song loops, and sets *loop when it does.
bool MidiSong_GetLoop(const MIDI_SONG *song, MIDI_LOOP *loop);
