#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Emulates the SC-88Pro's LSP effect processor, a DSP that runs a 384-word
// program once a sample. Ported from MAME (BSD-3-Clause); lsp.c names the
// file.

typedef struct MIDI_SC88_LSP MIDI_SC88_LSP;

// Creates a reset LSP. MidiSc88Lsp_Destroy releases it.
RESULT MidiSc88Lsp_Create(const ALLOCATOR *allocator, MIDI_SC88_LSP **out);

// Resets the LSP: its memories clear and it stops.
void MidiSc88Lsp_Reset(MIDI_SC88_LSP *lsp);

// Reads the host register at offset, 0 to 0xFF.
uint8_t MidiSc88Lsp_HostRead(const MIDI_SC88_LSP *lsp, uint32_t offset);

// Writes the host register at offset.
void MidiSc88Lsp_HostWrite(MIDI_SC88_LSP *lsp, uint32_t offset, uint8_t data);

// Sets the sample on serial input channel 0 (left) or 1 (right).
void MidiSc88Lsp_SerialWrite(MIDI_SC88_LSP *lsp, int channel, int32_t sample);

// Returns the last sample on serial output channel 0 (left) or 1 (right).
int32_t MidiSc88Lsp_SerialRead(const MIDI_SC88_LSP *lsp, int channel);

// Runs the program to the end of the current sample, if it runs.
void MidiSc88Lsp_RunSample(MIDI_SC88_LSP *lsp);

// Releases the LSP. Accepts nullptr.
void MidiSc88Lsp_Destroy(MIDI_SC88_LSP *lsp);
