#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/vfs.h"
#include "midi/session.h"
#include "midi/synth.h"

// Plays a game's .mid songs on a MIDI session, at the game's tick rate. A
// mod's midi/<name>.mid plays in place of a song.

// Prepares a session for the game's songs on the synth that settings
// choose. settings and files must outlive it.
MIDI_SESSION *MidiMusic_Create(
    const MIDI_SETTINGS *settings, VFS *files, const ALLOCATOR *allocator);

// Opens the session and plays the .mid file in the session's files named
// like path, whatever its extension, from its start; a mod's
// midi/<name>.mid overrides it. Fails, with nothing playing, when the session
// fails to open. A file that is missing or bad logs a warning and plays
// silence, as in the originals.
RESULT MidiMusic_Play(MIDI_SESSION *session, const char *path);

// Advances the session to the given game tick since MidiMusic_Create, at
// sixty ticks a second.
void MidiMusic_Advance(MIDI_SESSION *session, uint64_t ticks);
