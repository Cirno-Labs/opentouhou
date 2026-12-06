#pragma once

#include "core/io/reader.h"

// Loads PMD 4.8 song and effect bank files into the structures the PMD
// driver's parts read.

#define PMD_EFFECT_COUNT 127
#define PMD_INSTRUMENT_SIZE 25
#define PMD_TRACK_COUNT 11
#define PMD_RHYTHM_LIMIT 128
#define PMD_MEMO_LIMIT 134

typedef struct {
    const uint8_t *bytes;
    size_t size;
    uint16_t tracks[PMD_TRACK_COUNT];
    uint16_t rhythm[PMD_RHYTHM_LIMIT];
    uint16_t rhythm_count;
    uint16_t instrument_offset;
    uint16_t instrument_count;
    uint16_t command_end;
} PMD_SONG;

typedef struct {
    const uint8_t *bytes;
    size_t size;
    uint16_t offsets[PMD_EFFECT_COUNT];
    uint16_t instrument_offset;
    uint16_t instrument_count;
} PMD_EFFECTS;

// Loads a PMD 4.8 OPN song with embedded instruments.
RESULT PmdData_LoadSong(
    READER *reader, const ALLOCATOR *allocator, PMD_SONG **out);

// Loads an OPN EFC bank; shared streams and duplicate instruments retain
// their file order. Allocator owns the bank after the reader closes.
RESULT PmdData_LoadEffects(
    READER *reader, const ALLOCATOR *allocator, PMD_EFFECTS **out);

// Returns the parameter bytes of instrument id in bank, or null when the
// bank lacks it.
const uint8_t *PmdData_FindEffectInstrument(
    const PMD_EFFECTS *bank, uint8_t id);

// Returns the parameter bytes of instrument id in song, or null when the
// song lacks it.
const uint8_t *PmdData_FindSongInstrument(const PMD_SONG *song, uint8_t id);
