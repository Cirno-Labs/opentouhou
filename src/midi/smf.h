#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/vfs.h"
#include "midi/song.h"

// Reads Standard MIDI Files, formats 0 and 1, into MIDI songs, with the
// loop markers and the tempo reading that the options select.

// Selects the conventions of a file beyond the standard.
typedef struct {
    // Is the controller that marks the loop start, or 0 for none. With
    // markers, the song always loops: from the last start marker before the
    // first end marker, or else from tick 0 at the end of the last track.
    uint8_t loop_start_controller;
    // Is the controller that marks the loop end, or 0 for none.
    uint8_t loop_end_controller;
    // Reads the bytes of a tempo in base 257 instead of 256: each byte adds
    // as tempo += (tempo << 8) + byte.
    bool tempo_in_base_257;
} MIDI_SMF_OPTIONS;

// Reads size bytes of data into a new finished song. options may be nullptr
// for a standard file. Keeps the channel and SysEx messages and the tempo
// changes, and drops the other meta events. On failure, *out is nullptr.
RESULT MidiSmf_Load(
    const uint8_t *data, size_t size, const MIDI_SMF_OPTIONS *options,
    const ALLOCATOR *allocator, MIDI_SONG **out);

// Reads the file at path in files, as MidiSmf_Load reads its bytes.
RESULT MidiSmf_Read(
    VFS *files, const char *path, const MIDI_SMF_OPTIONS *options,
    const ALLOCATOR *allocator, MIDI_SONG **out);
