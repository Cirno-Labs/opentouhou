#pragma once

#include "core/io/reader.h"

// Models TH04's process-local beeper effects at tempo 120, independently
// of the resident FM driver. Selects the original 8 or 10 MHz PIT clock.
void Beeper_Init(bool clock8);
void Beeper_Shutdown(void);

// Appends EFS decimal streams. Retains completed effects and partial writes
// on failure. WORD arithmetic wraps; FF discards an undelimited number.
// Rejects input above 65534 bytes or an already full bank before mutation.
RESULT Beeper_Read(READER *reader);

// Starts signed one-based effect IDs. Rejection leaves playback unchanged;
// the original sound-control owner ignores this rejection for empty banks.
// Retriggering retains the IRQ phase.
RESULT Beeper_Play(int16_t effect);

// Advances PIT interrupts and samples mode 3 at 48000 Hz, at each sample's
// end. Uses host gain +/-8192. Null output advances the same clock silently.
// Splitting a render into blocks preserves state and samples.
void Beeper_Render(int16_t *out, size_t frames);
