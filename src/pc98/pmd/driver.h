#pragma once

#include "pc98/opna.h"
#include "pc98/pmd/board.h"
#include "pc98/pmd/data.h"

// Plays PMD songs and effects through an opaque driver; pc98/pmd/state.h
// holds its state for the parts.

typedef struct PMD PMD;

// One sequence part's current note, as PMD's work area holds it.
typedef struct {
    uint8_t note; // octave in bits 7..4, semitone in 3..0; 0xff at rest
    uint8_t remaining; // ticks left in the note
    uint8_t gate; // the remaining count at which the key goes off
} PMD_PART_NOTE;

// Plays PMD 4.8 songs and effects at 48000 Hz. Board 26 has three FM
// voices and SSG drums; board 86 and YMF288 have six FM voices and rhythm.
// YMF288 omits OPNA ADPCM control writes.
// Effects borrow the last physical FM voice.
// Loads the first Timer B interval from initial_timer_b, then selects
// the idle value 200 without reloading that interval.
// Malformed playback data is fatal. Unlike Mdrv_Create, it takes no
// songs: PMD holds one song at a time, which Pmd_SetSong swaps in.
RESULT Pmd_Create(
    const PMD_EFFECTS *effects, PMD_BOARD board, uint8_t initial_timer_b,
    const ALLOCATOR *allocator, PMD **out);

// Replaces song data without stopping playback. Stop first when changing
// songs outside an original driver sequence that loads while playing.
void Pmd_SetSong(PMD *pmd, const PMD_SONG *song);

// Replaces resident EFC bytes without restarting music, effects or timers.
// Copies the bank and retains the driver allocator for later size changes.
RESULT Pmd_LoadEffects(PMD *pmd, const PMD_EFFECTS *effects);

void Pmd_Start(PMD *pmd);
void Pmd_Stop(PMD *pmd);

// Steps the fade attenuation by speed every eight Timer A ticks, as PMD's
// fade call does: a positive speed fades out to silence and a negative one
// fades in to full volume. Unlike Mdrv_Fade, the argument is a step size,
// because PMD fades by a step per fixed interval.
void Pmd_Fade(PMD *pmd, int8_t speed);

// Retains the cumulative measure count after stopping playback.
uint16_t Pmd_GetMeasure(const PMD *pmd);

// Reads part 0..5 (FM) or 6..8 (SSG) of the sequence.
PMD_PART_NOTE Pmd_GetPartNote(const PMD *pmd, uint8_t part);

// Renders frames as Opna_Render does, without clipping or DC removal. A
// null output discards the frames. Malformed song data is fatal.
void Pmd_Render(PMD *pmd, OPNA_FRAME *output, size_t frames);

// Services timers before a command or measure query between PCM samples.
// Uses Opna_AdvanceTo's absolute time and unfinished-sample preconditions.
void Pmd_AdvanceTo(PMD *pmd, uint64_t time);

// Plays a zero-based effect of the bank, borrowing the last physical FM
// voice while masked music keeps advancing. Restores music at stop; the
// next note boundary resumes keys. Inline masks apply after dispatch.
// Unlike Mdrv_PlayEffect, it returns a RESULT: an effect outside the bank,
// a failed driver or bad effect data fails the call, and the caller
// decides, where MDRV98 treats a bad effect as fatal.
RESULT Pmd_PlayEffect(PMD *pmd, uint8_t effect);

// Returns the chip's next timer time as Opna_GetNextTimerTime does, in
// fifths of a chip cycle, or UINT64_MAX when both timers are off.
uint64_t Pmd_GetNextTimerTime(const PMD *pmd);
