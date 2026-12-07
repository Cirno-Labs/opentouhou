#pragma once

#include "core/base/memory.h"
#include "pc98/mdrv/data.h"
#include "pc98/mdrv/types.h"

// Steps MDRV98's music and effect tracks through their commands on each
// timer B IRQ.

// Plays music when music is set and effects otherwise, on a private copy of
// the command bytes that F6/F7 counters modify.
typedef struct {
    const MDRV_MUSIC *music;
    MDRV_TRACK_STATE *tracks;
    uint8_t *work;
    size_t work_size;
    uint32_t commands_start;
    uint32_t commands_end;
    uint16_t track_count;
    uint16_t capacity;
    uint8_t effect_counter;
    bool playing;
} MDRV_SEQUENCE;

// Allocates a sequence for size bytes of commands and capacity tracks.
void MdrvSequence_Create(
    MDRV_SEQUENCE *sequence, size_t size, uint16_t capacity,
    const ALLOCATOR *allocator);

// Checks that a song fits the workspace and the physical channel slots.
RESULT MdrvSequence_Validate(const MDRV_MUSIC *song);

// Copies a song into the music sequence and starts its tracks.
void MdrvSequence_Load(MDRV_SEQUENCE *music, const MDRV_MUSIC *song);

// Starts an effect's tracks on the effect sequence.
void MdrvSequence_StartEffect(
    MDRV_SEQUENCE *sequence, const MDRV_EFFECT *effect);

// Stops a sequence's tracks, keying off their voices when voice is set.
void MdrvSequence_Stop(MDRV *mdrv, MDRV_SEQUENCE *sequence, bool voice);

// Advances music and effects on one timer B IRQ. Each SSG channel runs its
// effect before its music, which keeps running but writes no ordinary output
// while the effect holds the channel.
void MdrvSequence_Tick(MDRV *mdrv);
