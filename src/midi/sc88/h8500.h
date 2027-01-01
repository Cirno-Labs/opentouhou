#pragma once

#include "core/base/allocator.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Runs the SC-88's main CPU, a Hitachi H8/510, cycle counted, with the
// on-chip peripherals. Ported from MAME (BSD-3-Clause); h8500.c names the
// files and the revision.

typedef struct MIDI_SC88_H8500 MIDI_SC88_H8500;

// Lists the I/O ports, in the order of the chip's port numbers 1 to 8.
typedef enum {
    MIDI_SC88_H8500_PORT_1,
    MIDI_SC88_H8500_PORT_2,
    MIDI_SC88_H8500_PORT_3,
    MIDI_SC88_H8500_PORT_4,
    MIDI_SC88_H8500_PORT_5,
    MIDI_SC88_H8500_PORT_6,
    MIDI_SC88_H8500_PORT_7,
    MIDI_SC88_H8500_PORT_8,
    MIDI_SC88_H8500_PORT_COUNT,
} MIDI_SC88_H8500_PORT;

// Lists the interrupt input pins.
typedef enum {
    MIDI_SC88_H8500_INPUT_IRQ0,
    MIDI_SC88_H8500_INPUT_IRQ1,
    MIDI_SC88_H8500_INPUT_IRQ2,
    MIDI_SC88_H8500_INPUT_IRQ3,
    MIDI_SC88_H8500_INPUT_NMI,
} MIDI_SC88_H8500_INPUT;

// Connects the CPU to its board. Addresses are 24 bits wide. Word accesses
// are big-endian and always at even addresses; the CPU splits one at an odd
// address into two byte accesses. The on-chip registers at 0x00FE80 to
// 0x00FFFF take precedence over the bus where the chip has them.
typedef struct {
    void *context;
    uint8_t (*read8)(void *context, uint32_t address);
    uint16_t (*read16)(void *context, uint32_t address);
    void (*write8)(void *context, uint32_t address, uint8_t value);
    void (*write16)(void *context, uint32_t address, uint16_t value);
    // Returns the levels on a port's pins. The CPU uses the bits of the
    // pins set as inputs.
    uint8_t (*read_port)(void *context, MIDI_SC88_H8500_PORT port);
    // Reports a port's output levels, with ddr giving the pins set as
    // outputs. Accepts nullptr.
    void (*write_port)(
        void *context, MIDI_SC88_H8500_PORT port, uint8_t data, uint8_t ddr);
    // Returns an A/D channel's input as a 10-bit value.
    uint16_t (*read_adc)(void *context, int channel);
} MIDI_SC88_H8500_BUS;

// Holds the registers as they stand between instructions.
typedef struct {
    uint16_t r[8];
    // Is the address of the next instruction, with CP in bits 16 to 23.
    uint32_t pc;
    uint16_t sr;
    uint8_t cp;
    uint8_t dp;
    uint8_t ep;
    uint8_t tp;
    uint8_t br;
} MIDI_SC88_H8500_REGISTERS;

// Creates a CPU on bus and resets it. MidiSc88H8500_Destroy releases it.
RESULT MidiSc88H8500_Create(
    const MIDI_SC88_H8500_BUS *bus, const ALLOCATOR *allocator,
    MIDI_SC88_H8500 **out);

// Resets the CPU and its on-chip peripherals, as the reset pin does. The
// reset vector is read by the first instruction step.
void MidiSc88H8500_Reset(MIDI_SC88_H8500 *cpu);

// Runs the CPU until its cycle count reaches cycles, finishing the last
// instruction past it. A sleeping CPU waits for an interrupt. Reports
// failure on an illegal instruction, which stops the CPU.
RESULT MidiSc88H8500_Run(MIDI_SC88_H8500 *cpu, uint64_t cycles);

// Runs one instruction, the reset or the entry to an interrupt. A sleeping
// CPU waits for the next on-chip event instead and returns false, as it
// does when no event is due. Reports failure as MidiSc88H8500_Run does.
RESULT MidiSc88H8500_Step(MIDI_SC88_H8500 *cpu, bool *ran);

// Returns the number of cycles run since the CPU was created. A cycle is
// one CPU state, half the crystal clock.
uint64_t MidiSc88H8500_GetCycles(const MIDI_SC88_H8500 *cpu);

// Sets the level of an interrupt input.
void MidiSc88H8500_SetInput(
    MIDI_SC88_H8500 *cpu, MIDI_SC88_H8500_INPUT input, bool asserted);

// Returns the registers.
MIDI_SC88_H8500_REGISTERS MidiSc88H8500_GetRegisters(
    const MIDI_SC88_H8500 *cpu);

// Releases the CPU. Accepts nullptr.
void MidiSc88H8500_Destroy(MIDI_SC88_H8500 *cpu);
