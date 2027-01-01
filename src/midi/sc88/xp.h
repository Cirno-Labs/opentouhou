#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Emulates the Roland XP PCM chip: 64 sample voices and the effect DSP that
// mixes them, one DSP pass a sample. Ported from MAME (BSD-3-Clause); xp.c
// names the file and board.c the revision.

typedef struct MIDI_SC88_XP MIDI_SC88_XP;

// Sets how many cycles the XP runs a second, a third of its 24.576 MHz
// clock.
#define MIDI_SC88_XP_CYCLE_RATE 8192000

// Sets how many serial output words a frame holds: two halves of ports B, C
// and D, in that order.
#define MIDI_SC88_XP_OUTPUTS 6

// Connects the XP to its board.
typedef struct {
    void *context;
    // Is the wave ROM, its chips one after another. Bits 24 to 26 of a
    // wave address select the chip.
    const uint8_t *wave;
    // Is the size of each chip in bytes.
    uint32_t chip_size;
    // Is the number of chips; addresses past them read 0.
    uint32_t chips;
    // Reports the level of the interrupt line.
    void (*irq)(void *context, bool state);
    // Takes a word strobed out of port B, C or D; port is twice the port
    // number plus the half. Accepts nullptr.
    void (*port_out)(void *context, int port, uint32_t data);
    // Returns the word that port A takes at a strobe. Accepts nullptr.
    uint32_t (*port_a_in)(void *context, int strobe);
} MIDI_SC88_XP_BUS;

// Creates an XP on bus and resets it. MidiSc88Xp_Destroy releases it.
RESULT MidiSc88Xp_Create(
    const MIDI_SC88_XP_BUS *bus, const ALLOCATOR *allocator,
    MIDI_SC88_XP **out);

// Resets the XP as its reset pin does: every voice stops and the memories
// clear.
void MidiSc88Xp_Reset(MIDI_SC88_XP *xp);

// Reads the 16-bit register at address in the host window, 0 to 0x3FFF.
uint16_t MidiSc88Xp_Read(MIDI_SC88_XP *xp, uint32_t address);

// Writes the 16-bit register at address in the host window.
void MidiSc88Xp_Write(MIDI_SC88_XP *xp, uint32_t address, uint16_t value);

// Runs one cycle. Returns true when it ends a frame, one output sample.
bool MidiSc88Xp_Step(MIDI_SC88_XP *xp);

// Returns the number of cycles in a frame.
uint32_t MidiSc88Xp_GetFrameCycles(const MIDI_SC88_XP *xp);

// Copies the last frame's serial output words, each a signed 24-bit value.
void MidiSc88Xp_GetOutputs(
    const MIDI_SC88_XP *xp, int32_t out[MIDI_SC88_XP_OUTPUTS]);

// Releases the XP. Accepts nullptr.
void MidiSc88Xp_Destroy(MIDI_SC88_XP *xp);
