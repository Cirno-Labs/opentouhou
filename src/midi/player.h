#pragma once

#include "core/audio/types.h"
#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "midi/song.h"
#include "midi/synth.h"

// Plays a MIDI song on a synth on the caller's clock, and renders the synth
// into a live bus of the mixer.

typedef struct MIDI_PLAYER MIDI_PLAYER;

// Creates a stopped player that renders synth into a live bus of group.
// synth must stay open until MidiPlayer_Destroy.
RESULT MidiPlayer_Create(
    MIDI_SYNTH *synth, const AUDIO_GROUP *group, const ALLOCATOR *allocator,
    MIDI_PLAYER **out);

// Stops the player and selects song for the next MidiPlayer_Play. song
// must stay valid until the next MidiPlayer_SetSong or MidiPlayer_Destroy.
// nullptr selects no song.
void MidiPlayer_SetSong(MIDI_PLAYER *player, const MIDI_SONG *song);

// Plays the song from its start at full volume. Does nothing without a
// song. A song without a loop stops after its last event.
void MidiPlayer_Play(MIDI_PLAYER *player);

// Stops the song and turns off every note.
void MidiPlayer_Stop(MIDI_PLAYER *player);

// Lowers the volume from where it is to 0, evenly over nanoseconds, then
// halts the song until the next MidiPlayer_Play; the notes still sounding
// ring out. The volume scales the channel volume controllers, so it works
// on every synth.
void MidiPlayer_FadeOut(MIDI_PLAYER *player, uint64_t nanoseconds);

// Lowers every channel volume controller by amount, down to 0, on top of
// the song's own levels. MidiPlayer_Play clears it.
void MidiPlayer_Attenuate(MIDI_PLAYER *player, uint8_t amount);

float MidiPlayer_GetVolume(const MIDI_PLAYER *player);

// Returns the ticks played since MidiPlayer_Play, counting every pass of
// the loop.
uint64_t MidiPlayer_GetTicks(const MIDI_PLAYER *player);

// Plays and renders up to elapsed_nanoseconds since MidiPlayer_Create.
// Fails when the time moves backward or the bus rejects the audio.
RESULT MidiPlayer_Advance(MIDI_PLAYER *player, uint64_t elapsed_nanoseconds);

// Stops the player and releases it, but not its synth. Accepts nullptr.
void MidiPlayer_Destroy(MIDI_PLAYER *player);
