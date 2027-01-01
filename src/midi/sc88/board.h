#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"
#include "core/vfs/types.h"

// Emulates a Roland SC-88 or SC-88Pro sound module, from the user's ROMs.
// Ported from MAME (BSD-3-Clause); board.c names the revision.

// Names the emulated modules.
typedef enum {
    MIDI_SC88_MODEL_SC88,
    MIDI_SC88_MODEL_SC88PRO,
} MIDI_SC88_MODEL;

typedef struct MIDI_SC88 MIDI_SC88;

// Sets the output rate of MidiSc88_Render, in frames per second.
#define MIDI_SC88_SAMPLE_RATE 48000

// Creates a module of model from the ROMs in folder of files, which are
// told apart by their contents, not their names. A chip may come as its
// own file or joined with the ones after it. Fails naming each ROM that is
// missing. Boots the firmware first, so the module takes MIDI at once.
// MidiSc88_Destroy releases the module.
RESULT MidiSc88_Create(
    MIDI_SC88_MODEL model, VFS *files, const char *folder,
    const ALLOCATOR *allocator, MIDI_SC88 **out);

// Sends bytes to the MIDI input. They arrive one byte every 320 us, as on
// a MIDI cable, from the current output position on.
void MidiSc88_Send(MIDI_SC88 *sc88, const uint8_t *data, uint32_t size);

// Writes the next frames of interleaved stereo at MIDI_SC88_SAMPLE_RATE to out,
// which holds frames * 2 samples.
void MidiSc88_Render(MIDI_SC88 *sc88, float *out, size_t frames);

// Releases the module. Accepts nullptr.
void MidiSc88_Destroy(MIDI_SC88 *sc88);
