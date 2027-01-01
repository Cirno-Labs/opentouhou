#pragma once

// Plays a game's MIDI music on the synth that the settings choose, opened
// on first use. A synth that fails logs one warning and stays closed, and
// the game plays its own music instead.

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/vfs.h"
#include "midi/smf.h"
#include "midi/song.h"
#include "midi/synth.h"

typedef struct MIDI_SESSION MIDI_SESSION;

// Is the size of the path that MidiSession_FindMod writes.
#define MIDI_SESSION_PATH_SIZE 256

// Returns the options of songs that loop from controller 2 back at
// controller 4, as the Windows games' .mid songs and mods' songs do.
MIDI_SMF_OPTIONS MidiSession_GetLoopOptions(void);

// Writes the path of a mod's song for the song at path: midi/<stem>.mid,
// where stem is path's file name without its extension. Returns whether
// files hold it.
bool MidiSession_FindMod(
    VFS *files, const char *path, char out[MIDI_SESSION_PATH_SIZE]);

// Prepares a session that opens the synth settings choose, from files.
// options read the files that MidiSession_Load reads, and may be nullptr
// for standard files. fallback begins the warning that a synth failure
// logs, such as "MIDI music plays on FM". settings, files and fallback
// must outlive the session, which MidiSession_Destroy releases.
MIDI_SESSION *MidiSession_Create(
    const MIDI_SETTINGS *settings, VFS *files, const MIDI_SMF_OPTIONS *options,
    const char *fallback, const ALLOCATOR *allocator);

// Opens the synth and the player, once. The first failure logs a warning
// and drops the song; it and every later call return a failure.
RESULT MidiSession_Open(MIDI_SESSION *session);

// Stops the player and reads the Standard MIDI File at path in files as the
// song for the next start. On failure the session holds no song.
RESULT MidiSession_Load(MIDI_SESSION *session, const char *path);

// Stops the player and takes song, or none for nullptr, for the next start.
// song must outlive its use.
void MidiSession_SetSong(MIDI_SESSION *session, const MIDI_SONG *song);

// Plays the song from its start at full volume, once the session is open.
void MidiSession_Play(MIDI_SESSION *session);

// Stops the song and turns off every note.
void MidiSession_Stop(MIDI_SESSION *session);

// Lowers the volume evenly to silence over seconds, then halts the song.
void MidiSession_FadeOut(MIDI_SESSION *session, float seconds);

// Lowers every channel's volume by amount until the next play.
void MidiSession_Attenuate(MIDI_SESSION *session, uint8_t amount);

// Returns the files that the session reads songs from.
VFS *MidiSession_GetFiles(const MIDI_SESSION *session);

// Returns the song for the next start or the playing one, or nullptr.
const MIDI_SONG *MidiSession_GetSong(const MIDI_SESSION *session);

// Returns the song ticks played since the start, or 0 while closed.
uint64_t MidiSession_GetTicks(const MIDI_SESSION *session);

// Returns the fade's volume from 1 down to 0, or 1 while closed.
float MidiSession_GetVolume(const MIDI_SESSION *session);

// Reports whether the synth failed to open or to render.
bool MidiSession_HasFailed(const MIDI_SESSION *session);

// Plays and renders up to elapsed_nanoseconds since MidiSession_Create.
// Time before the open plays nothing. A synth that fails to render fails
// as one that fails to open does.
void MidiSession_Advance(MIDI_SESSION *session, uint64_t elapsed_nanoseconds);

// Stops the song and releases the session and its synth. Accepts nullptr.
void MidiSession_Destroy(MIDI_SESSION *session);
