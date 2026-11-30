#pragma once

// Owns scene music and sound-effect priority over the PMD driver.
// Native music uses FM; effects remain available while music is off.

#include "th03/assets/data.h"

#include "pc98/pmd.h"

// Binds preloaded songs and the FM driver. Null disables music controls.
void Audio_InitMusic(PMD *pmd, const MUSIC_ASSETS *songs, bool on);

// Loads a song even while music is off. Stop before replacing a playing song.
void Audio_LoadSong(MUSIC_ID song);
void Audio_StartSong(void);
void Audio_StopSong(void);
void Audio_SwitchSong(MUSIC_ID song);

// Applies each options toggle in call order, restarting the loaded song.
void Audio_RestartMusic(bool on);

// Binds the driver and resets effect priority. Null disables effects.
void Audio_InitEffects(PMD *pmd);

// Clears the pending priority and hold time without stopping the voice.
void Audio_ResetEffects(void);

// Selects an effect; equal priority restarts its hold. Negative IDs are
// silent results from attack owners. Playback starts in UpdateEffects.
void Audio_PlayEffect(int16_t id);
void Audio_UpdateEffects(void);
