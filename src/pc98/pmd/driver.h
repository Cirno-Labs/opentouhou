#pragma once

#include "pc98/opna.h"
#include "pc98/pmd/board.h"
#include "pc98/pmd/data.h"

// Plays PMD songs and effects through an opaque driver; pc98/pmd/state.h
// holds its state for the parts.

typedef struct PMD PMD;

// Holds the current note of one part.
typedef struct {
    // The octave in bits 7..4 and the semitone in 3..0, or 0xff at rest.
    uint8_t note;

    // The ticks left in the note.
    uint8_t remaining;

    // The remaining count at which the key goes off.
    uint8_t gate;
} PMD_PART_NOTE;

// Plays PMD 4.8 songs and effects at 48000 Hz on board, the effects on the
// last FM voice. initial_timer_b is the first Timer B interval. Malformed
// data is fatal. Songs come through Pmd_SetSong.
RESULT Pmd_Create(
    const PMD_EFFECTS *effects, PMD_BOARD board, uint8_t initial_timer_b,
    const ALLOCATOR *allocator, PMD **out);

// Swaps the song while it plays. Stop first, unless the original loads the
// song while playing.
void Pmd_SetSong(PMD *pmd, const PMD_SONG *song);

// Replaces the resident effect bank (copied) without restarting anything.
RESULT Pmd_LoadEffects(PMD *pmd, const PMD_EFFECTS *effects);

void Pmd_Start(PMD *pmd);
void Pmd_Stop(PMD *pmd);

// Steps the fade by speed every eight Timer A ticks. A positive speed
// fades out.
void Pmd_Fade(PMD *pmd, int8_t speed);

// The cumulative measure count, kept after playback stops.
uint16_t Pmd_GetMeasure(const PMD *pmd);

// Reads part 0..5 (FM) or 6..8 (SSG) of the sequence.
PMD_PART_NOTE Pmd_GetPartNote(const PMD *pmd, uint8_t part);

// Renders frames as Opna_Render does, without clipping or DC removal. A
// nullptr output discards the frames.
void Pmd_Render(PMD *pmd, OPNA_FRAME *output, size_t frames);

// Services timers up to time, under Opna_AdvanceTo's preconditions.
void Pmd_AdvanceTo(PMD *pmd, uint64_t time);

// Plays a bank effect, counted from 0, on the last FM voice. The music it
// masks keeps running and is heard again after it. Fails for an effect
// outside the bank or for bad data.
RESULT Pmd_PlayEffect(PMD *pmd, uint8_t effect);

// Returns Opna_GetNextTimerTime for the chip of the driver.
uint64_t Pmd_GetNextTimerTime(const PMD *pmd);
