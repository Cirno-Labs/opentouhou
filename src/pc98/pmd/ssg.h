#pragma once

#include "pc98/pmd/part.h"

// Drives PMD's three SSG noise-capable music channels, one part each,
// sharing the chip's noise generator between them.

typedef struct {
    PMD_PART channels[3];
    PMD_CONTROL *control;
    PMD_CHIP *chip;
    uint8_t noise;
    uint8_t volume_down;
    uint8_t effect_id;
    bool effect_active;
} MUSIC_SSG;

// Shares driver control and the chip register shadow with FM and percussion.
void PmdSsg_Init(MUSIC_SSG *ssg, PMD_CONTROL *control, PMD_CHIP *chip);

// Reset and stop retain DAC levels and leave SSG3 to an active effect.
// Noise writes wait until effect_id bit 7 is set, as after termination.
void PmdSsg_Reset(MUSIC_SSG *ssg);
void PmdSsg_Stop(MUSIC_SSG *ssg);

void PmdSsg_Begin(
    MUSIC_SSG *ssg, uint8_t part, uint8_t mask, uint8_t remaining);
void PmdSsg_Advance(
    MUSIC_SSG *ssg, uint8_t part, uint8_t mask, uint8_t timer_delta);
RESULT PmdSsg_PlayNote(
    MUSIC_SSG *ssg, uint8_t part, uint8_t mask, uint8_t note, uint8_t duration,
    bool slur, bool next_tie, uint8_t timer_delta);
RESULT PmdSsg_Glide(
    MUSIC_SSG *ssg, uint8_t part, uint8_t mask, uint8_t note, uint8_t target,
    uint8_t duration, bool slur, bool next_tie, uint8_t timer_delta);
void PmdSsg_End(MUSIC_SSG *ssg, uint8_t part);
void PmdSsg_RunCommand(
    MUSIC_SSG *ssg, uint8_t part, uint8_t mask, uint8_t opcode,
    const uint8_t *parameters);
