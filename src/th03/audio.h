#pragma once

// Owns the game's sound-effect priority and hold time over the PMD driver.

#include "pc98/pmd.h"

// Binds the driver and resets effect priority. Null disables effects.
void Audio_InitEffects(PMD *pmd);

// Clears the pending priority and hold time without stopping the voice.
void Audio_ResetEffects(void);

// Selects an effect; equal priority restarts its hold. Negative IDs are
// silent results from attack owners. Playback starts in UpdateEffects.
void Audio_PlayEffect(int16_t id);
void Audio_UpdateEffects(void);
