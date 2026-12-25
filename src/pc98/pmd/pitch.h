#pragma once

#include "pc98/pmd/registers.h"

// Tracks one channel's frequency and portamento glide between notes,
// written to the FM or SSG pitch registers each tick.

typedef struct {
    uint16_t frequency;
    uint16_t glide;
    int16_t glide_step;
    int16_t glide_remainder;
    uint8_t note;
} PMD_PITCH;

// Clears a channel's pitch and glide.
void PmdPitch_Init(PMD_PITCH *pitch);

// Adds transpose and master to note as bytes, wrapping the octave. Note 0F
// stays as it is.
uint8_t PmdPitch_Transpose(uint8_t note, int8_t transpose, int8_t master);

// Sets the frequency from the octave in bits 6..4 of note and the semitone
// in bits 3..0. A low nibble of F sets note to FF. Semitones C to E are
// rejected and change nothing.
RESULT PmdPitch_SetNote(
    PMD_PITCH *pitch, uint8_t note, bool keep_rest_frequency);

// Glides toward target_frequency over duration steps. A zero duration is
// rejected.
RESULT PmdPitch_StartGlide(
    PMD_PITCH *pitch, uint16_t target_frequency, uint8_t duration);

// Advances the glide by one step.
void PmdPitch_StepGlide(PMD_PITCH *pitch);

uint16_t PmdPitch_GetFrequency(
    const PMD_PITCH *pitch, int16_t detune,
    const PMD_FM_MODULATION modulation[2]);

// Writes the pitch registers of FM channel 0 to 5 from the frequency, the
// glide, the detune and up to two modulation words, where nullptr gives
// none. A zero frequency writes nothing.
void PmdPitch_Render(
    const PMD_PITCH *pitch, uint8_t channel, int16_t detune,
    const PMD_FM_MODULATION modulation[2], PMD_CHIP *chip);
