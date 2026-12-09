#pragma once

#include "pc98/mdrv/data.h"
#include "pc98/mdrv/driver.h"
#include "pc98/mdrv/sequence.h"
#include "pc98/mdrv/types.h"
#include "pc98/mdrv/voice.h"
#include "pc98/opna.h"

// Combines the chip, the voices and the music and effect sequences into
// the driver that pc98/mdrv/driver.h exposes. Only the parts and their
// tests include this header.

// Holds a song with its FM and SSG programs decoded.
typedef struct {
    const MDRV_SONG *asset;
    MDRV_FM_PROGRAM *fm;
    MDRV_SSG_PROGRAM *ssg;
} MDRV_DECODED_SONG;

struct MDRV {
    OPNA *chip;
    MDRV_DECODED_SONG *songs;
    size_t song_count;
    size_t song;
    const MDRV_EFFECTS *effects;
    MDRV_SSG_PROGRAM *effect_programs;
    MDRV_SEQUENCE music_sequence;
    MDRV_SEQUENCE effect_sequence;
    MDRV_VOICE music[10];
    MDRV_VOICE effect[3];
    MDRV_SSG_PROGRAM patterns[6];
    uint8_t registers[512];
    uint8_t rhythm[6];
    uint8_t music_mixer;
    uint8_t music_noise;
    uint8_t fm_balance;
    uint8_t rhythm_balance;
    uint8_t timer_b;
    uint8_t fade_interval;
    uint8_t fade_counter;
    uint8_t fade_direction;
    uint8_t fade_amount;
    bool fading;
};
