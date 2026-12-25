#pragma once

#include "core/base/result.h"
#include "pc98/pmd/chip.h"

// Plays PMD's SSG effects, the drum and effect samples on the noise
// channel, separate from the FM rhythm part.

#define PMD_SSG_EFFECT_LIMIT 128

typedef struct {
    const uint8_t *bytes;
    size_t size;
    uint16_t offsets[PMD_SSG_EFFECT_LIMIT];
    uint8_t priorities[PMD_SSG_EFFECT_LIMIT];
    uint8_t count;
} PMD_SSG_EFFECT_BANK;

typedef struct {
    const PMD_SSG_EFFECT_BANK *bank;
    PMD_CHIP *chip;
    uint16_t position;
    uint16_t tone;
    int16_t tone_sweep;
    uint8_t noise;
    uint8_t noise_sweep;
    uint8_t noise_count;
    uint8_t count;
    uint8_t priority;
    uint8_t id;
} PMD_SSG_EFFECTS;

// Binds the static table compiled into the original PMD driver.
RESULT PmdSsgEffect_LoadTable(PMD_SSG_EFFECT_BANK *out);

// Shares the borrowed chip and its register shadow with music playback.
void PmdSsgEffect_Init(
    PMD_SSG_EFFECTS *effects, const PMD_SSG_EFFECT_BANK *bank, PMD_CHIP *chip);

// Requests effect id. It replaces an effect of equal or lower priority and
// writes its first frame at once. A rejected request still sets the ID, as
// in PMD. An invalid id changes nothing.
RESULT PmdSsgEffect_Play(PMD_SSG_EFFECTS *effects, uint8_t id);

// Runs one Timer A call of the effect, if there is one. It allocates
// nothing.
RESULT PmdSsgEffect_Step(PMD_SSG_EFFECTS *effects);

// Silences SSG3, clears the priority and sets the ID to FF.
void PmdSsgEffect_Stop(PMD_SSG_EFFECTS *effects);
