#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Emulates the SC-88's sub CPU at a high level: it parses MIDI and hands the
// main CPU one message per interrupt. Ported from MAME (BSD-3-Clause); sub.c
// names the file and board.c the revision.

typedef struct MIDI_SC88_SUB MIDI_SC88_SUB;

// Sets how many board ticks make a second. Every time the sub CPU takes or
// returns is a count of these ticks.
#define MIDI_SC88_TICK_RATE ((uint64_t)15360000000)

// Stands for a time that never comes.
#define MIDI_SC88_NEVER UINT64_MAX

// Connects the sub CPU to its board.
typedef struct {
    void *context;
    // Reports the level of the interrupt line to the main CPU.
    void (*irq)(void *context, bool state);
} MIDI_SC88_SUB_BUS;

// Creates a sub CPU on bus and resets it. MidiSc88Sub_Destroy releases it.
RESULT MidiSc88Sub_Create(
    const MIDI_SC88_SUB_BUS *bus, const ALLOCATOR *allocator,
    MIDI_SC88_SUB **out);

// Resets the sub CPU: its queues empty and its timers stop.
void MidiSc88Sub_Reset(MIDI_SC88_SUB *sub);

// Drives the reset pin, active low. The sub CPU resets as the pin falls.
void MidiSc88Sub_SetResetPin(MIDI_SC88_SUB *sub, bool state);

// Reads the byte at offset in the system bus window, 0 to 0xFF, at time now.
uint8_t MidiSc88Sub_Read(MIDI_SC88_SUB *sub, uint32_t offset, uint64_t now);

// Writes the byte at offset in the system bus window at time now.
void MidiSc88Sub_Write(
    MIDI_SC88_SUB *sub, uint32_t offset, uint8_t data, uint64_t now);

// Takes a byte received from MIDI input source (0 to 2) at time now.
void MidiSc88Sub_Receive(
    MIDI_SC88_SUB *sub, int source, uint8_t data, uint64_t now);

// Returns when the next timer fires, or MIDI_SC88_NEVER.
uint64_t MidiSc88Sub_GetNextEvent(const MIDI_SC88_SUB *sub);

// Fires every timer due at or before now, in time order.
void MidiSc88Sub_RunEvents(MIDI_SC88_SUB *sub, uint64_t now);

// Releases the sub CPU. Accepts nullptr.
void MidiSc88Sub_Destroy(MIDI_SC88_SUB *sub);
