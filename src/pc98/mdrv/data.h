#pragma once

#include "core/io/reader.h"

// Loads MDRV98 song and instrument files into the structures
// pc98/mdrv/driver.h plays.

#define MDRV_FM_INSTRUMENT_SIZE 32
#define MDRV_SSG_ENVELOPE_SIZE 6
#define MDRV_EFFECT_MAX_CHANNELS 3

typedef struct {
    uint16_t offset;

    // Holds the kind of the track (80 FM, 40 SSG, 20 PCM or 10 rhythm) plus
    // its channel. A value of 0 disables the track.
    uint8_t channel;

    uint8_t reserved;
} MDRV_TRACK;

typedef struct {
    uint8_t channel_count;
    uint8_t base_channel;
    uint16_t block_offset;
    uint16_t stream_offsets[MDRV_EFFECT_MAX_CHANNELS];
} MDRV_EFFECT;

typedef struct {
    const uint8_t *bytes;
    size_t size;
    const MDRV_TRACK *tracks;
    uint8_t track_count;

    // The song flags. Bit 80 repeats the song.
    uint8_t flags;
    uint8_t metadata_flags;

    uint8_t reserved;
    uint16_t hardware;
    uint16_t commands_offset;
    uint16_t fm_offset;
    uint16_t ssg_offset;
    uint16_t fm_count;
    uint16_t ssg_count;

    // The PCM file name in UTF-8, or nullptr.
    const char *pcm_name;

    // The SPM file name in UTF-8, or nullptr.
    const char *spm_name;

    // The title in UTF-8, or nullptr.
    const char *title;
} MDRV_SONG;

typedef struct {
    const uint8_t *bytes;
    size_t size;

    // The effects, indexed from 0. The DOS playback API numbers them from 1.
    const MDRV_EFFECT *effects;
    uint16_t effect_count;
    uint16_t ssg_offset;
    uint16_t ssg_count;

    uint16_t reserved[5];
} MDRV_EFFECTS;

// Loads an MDRV2 MDT 2.3 song or an MDE 1.0 effect bank from the rest of
// reader, at most 65536 bytes. Offsets count from the position of the
// reader, and a load that succeeds consumes the record. The asset is one
// block from allocator, which outlives the reader. A failed load allocates
// nothing.
RESULT MdrvData_LoadSong(
    READER *reader, const ALLOCATOR *allocator, MDRV_SONG *out);
RESULT MdrvData_LoadEffects(
    READER *reader, const ALLOCATOR *allocator, MDRV_EFFECTS *out);
