#pragma once

// The PC-98-86 board's YM2608 (OPNA): FM, SSG and rhythm voices run
// through the vendored emulator cores, with its two timers.

#include "core/base/memory.h"

typedef struct OPNA OPNA;

typedef struct {
    // The signed stereo sum of the FM and rhythm voices.
    int32_t fm_rhythm[2];

    // The DAC level of each SSG voice, with a nominal peak of 5461.
    int32_t ssg[3];
} OPNA_FRAME;

// Runs at each deadline of a timer; time is the deadline.
typedef void (*OPNA_TIMER_CALLBACK)(
    void *context, OPNA *chip, unsigned timer, uint64_t time);

// Emulates one YM2608 after the libvgm model, without ADPCM memory or busy
// timing. Create allocates one lifetime group from allocator and nothing
// after. Create instances one at a time, each owned by one thread.
OPNA *Opna_Create(
    const ALLOCATOR *allocator, OPNA_TIMER_CALLBACK callback, void *context);
void Opna_Reset(OPNA *chip);

// Writes a port or a banked register (000 to 1FF) at the current time, or
// reads a port. IsIrqAsserted reports the masked interrupt line.
void Opna_WritePort(OPNA *chip, uint8_t port, uint8_t value);
void Opna_Write(OPNA *chip, uint16_t reg, uint8_t value);
uint8_t Opna_ReadPort(OPNA *chip, uint8_t port);
bool Opna_IsIrqAsserted(const OPNA *chip);

// Renders frames at 48000 Hz from a 7987200 Hz clock, without clipping, DC
// removal or mixing. A nullptr output discards the frames. Time counts
// fifths of a chip cycle from Reset, 832 per frame. The timer callback may
// touch registers, but must not call Reset, Render or AdvanceTo.
void Opna_Render(OPNA *chip, OPNA_FRAME *output, size_t frames);

// Advances the unfinished frame to time, which lies before the end of the
// frame. Render completes the frame.
void Opna_AdvanceTo(OPNA *chip, uint64_t time);

uint64_t Opna_GetTime(const OPNA *chip);

// Returns the earliest deadline of timers A and B, or UINT64_MAX when both
// are off. It ignores the IRQ masks. In a callback, a tied timer can still
// equal the time.
uint64_t Opna_GetNextTimerTime(const OPNA *chip);
