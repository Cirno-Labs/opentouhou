#pragma once

// Plays a mod's midi/<song>.mid in place of a PC-98 game's FM song, on a
// MIDI session.

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/vfs.h"
#include "midi/session.h"
#include "midi/song.h"
#include "midi/synth.h"

// Loads a mod's midi/<name>.mid, where name is the FM song's file name; its
// extension is dropped. Sets *out to nullptr when the mod has no such file.
RESULT MidiOverride_LoadSong(
    VFS *files, const char *name, const ALLOCATOR *allocator, MIDI_SONG **out);

// Prepares a session for the mods' songs on the synth that settings
// choose. settings and files must outlive it.
MIDI_SESSION *MidiOverride_Create(
    const MIDI_SETTINGS *settings, VFS *files, const ALLOCATOR *allocator);

// Stops the session and loads name's song from the session's files, as
// MidiOverride_LoadSong does, then opens the session. Without such a file,
// or when the session fails to open, the session holds no song and the
// game plays its FM song.
RESULT MidiOverride_Load(MIDI_SESSION *session, const char *name);

// Fades the song to silence in the time that PMD's fade at speed 1..127
// takes, then halts it.
void MidiOverride_FadePmd(MIDI_SESSION *session, int8_t speed);

// Returns the measures played since the start, four beats each.
uint16_t MidiOverride_GetMeasure(const MIDI_SESSION *session);
