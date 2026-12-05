#pragma once

// Plays scene music and sound effects by priority over the PMD driver.
// Native music uses FM; effects remain available while music is off.

#include "th03/assets/loaders/data.h"

#include "pc98/pmd.h"
#include "pc98/pmd/output.h"

// Binds preloaded songs and the FM driver. Null disables music controls.
void Audio_InitMusic(
    PMD *pmd, PMD_OUTPUT *output, const MUSIC_ASSETS *songs, bool on);

// Advances synthesis and fade observations to elapsed microseconds from
// the sampled host origin. Repeated or earlier times do not advance twice.
RESULT Audio_Advance(uint64_t elapsed_microseconds);

// Loads a song even while music is off. Stop before replacing a playing song.
void Audio_LoadSong(MUSIC_ID song);
void Audio_StartSong(void);
void Audio_StopSong(void);
void Audio_SwitchSong(MUSIC_ID song);

// Applies each options toggle in call order, restarting the loaded song.
void Audio_RestartMusic(bool on);

// Fades at speed 1..127. Fade completion uses the sampled clock, including
// Timer A overflows before the next whole audio sample.
void Audio_FadeSong(uint8_t speed);
bool Audio_IsSongFaded(void);

// Reports enabled FM music and its deterministic driver measure.
bool Audio_IsMusicOn(void);
uint16_t Audio_GetSongMeasure(void);

// Binds the driver and resets effect priority. Null disables effects.
void Audio_InitEffects(PMD *pmd);

// Clears the pending priority and hold time without stopping the voice.
void Audio_ResetEffects(void);

// Selects an effect; equal priority restarts its hold. Negative IDs are
// silent results from attack owners. Playback starts in UpdateEffects.
void Audio_PlayEffect(int16_t id);
void Audio_UpdateEffects(void);

// Plays a script effect immediately, without changing battle priority.
void Audio_PlayEffectNow(uint8_t id);
