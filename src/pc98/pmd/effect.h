#pragma once

#include "pc98/pmd/data.h"
#include "pc98/pmd/part.h"

// Plays one sound effect sequence over a part, independent of and able
// to interrupt the music tracks.

typedef struct {
    PMD_PART channel;
    PMD_CHIP *chip;
    PMD_CONTROL control;
    const ALLOCATOR *allocator;
    uint8_t *work;
    size_t work_size;
    uint64_t step;
    uint16_t position;
    uint16_t repeat_position;
    uint16_t instrument_offset;
    uint8_t remaining;
    uint8_t id;
    uint8_t timer_delta;
    bool playing;
    bool failed;
    bool repeat;
    bool ended;
} PMD_EFFECT_PLAYER;

// Sets up player on an FM channel. Loop bytes that commands change persist.
RESULT PmdEffect_Init(
    PMD_EFFECT_PLAYER *player, const PMD_EFFECTS *bank,
    const ALLOCATOR *allocator, PMD_CHIP *chip, uint8_t channel);

// Replaces the bank without touching playback or the chip. The allocator
// given to Init must still be valid. An invalid bank changes nothing.
RESULT PmdEffect_Load(PMD_EFFECT_PLAYER *player, const PMD_EFFECTS *bank);

// Stops the current effect and starts id. An invalid id changes nothing.
RESULT PmdEffect_Play(PMD_EFFECT_PLAYER *player, uint8_t id);

// Silences an active effect without restoring the music it cut.
void PmdEffect_Stop(PMD_EFFECT_PLAYER *player);

// Runs one step of the effect. timer_delta is the wrapping difference of
// the Timer A counter, and fade_refresh asks for the extra level rewrite of
// the driver. Invalid data stops the effect in silence and sets failed.
RESULT PmdEffect_Step(
    PMD_EFFECT_PLAYER *player, uint8_t timer_delta, bool fade_refresh);
