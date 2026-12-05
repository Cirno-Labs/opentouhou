#pragma once

// Keeps PMD rendering in step with each frame's measured samples. Owns
// song changes, fades and huuma.efc effect priorities. Effects are named
// by their game events; shared sounds list the other events.

#include "th02/assets/loaders/data.h"
#include "th02/input.h"

#include "pc98/pmd.h"
#include "pc98/pmd/output.h"

// clang-format off
typedef enum {
    SOUND_EFFECT_NONE           = -1, // No effect.
    SOUND_EFFECT_SHOT           = 1,  // The player's shot.
    SOUND_EFFECT_BOSS_HEAVY_HIT = 2,  // Boss heavy hit; also miss, item drop.
    SOUND_EFFECT_PATTERN_FIRE   = 3,  // Boss pattern fires; also enemy death.
    SOUND_EFFECT_HIT            = 4,  // A boss or an enemy hit.
    SOUND_EFFECT_MIMA_BEAM      = 5,  // Mima's beam.
    SOUND_EFFECT_PILLAR         = 6,  // Pillar appears; also title flash.
    SOUND_EFFECT_PILLAR_FALL    = 7,  // Pillar's last phase; also Marisa fan.
    SOUND_EFFECT_EXTEND         = 8,  // An extra life or bomb.
    SOUND_EFFECT_ATTACK_START   = 9,  // Boss attack begins; also bomb, summon.
    SOUND_EFFECT_ATTACK_RELEASE = 10, // Boss attack fires; also dialogue.
    SOUND_EFFECT_BIT_BLOCK      = 11, // Marisa's bit blocks a hit.
    SOUND_EFFECT_ITEM           = 13, // Item pickup; also new game start.
    SOUND_EFFECT_BLAST          = 14, // Boss blast; also the vortex.
    SOUND_EFFECT_BOMB_1         = 15, // The bomb's first stage.
    SOUND_EFFECT_BOMB_2         = 16, // The bomb's second stage.
    SOUND_EFFECT_BOMB_3         = 17, // The bomb's third stage.
    SOUND_EFFECT_EXPLOSION      = 18, // A boss explosion's first frame.
} SOUND_EFFECT;

// clang-format on

// Begins a tick with its measured samples, valid during the tick; without
// them the tick takes the fixed interval.
void Audio_Begin(const INPUT_TIME_SAMPLE *samples, size_t count);

void Audio_End(void);

bool Audio_Failed(void);
RESULT Audio_TakeError(void);

// Binds the driver and output to the clock and the songs to the player
// until the next call, with the music on or off; a null pmd stops both.
void Audio_InitMusic(
    PMD *pmd, PMD_OUTPUT *output, const MUSIC_ASSETS *songs, bool on);

void Audio_LoadSong(MUSIC_ID song);

// Starts the loaded song, or stops the music while it is off or nothing
// is loaded.
void Audio_StartSong(void);
void Audio_StopSong(void);

// Stops the song while the music is on, then loads and starts song.
void Audio_SwitchSong(MUSIC_ID song);

// Fades the song out at speed 1..127 while the music is on.
void Audio_FadeSong(uint8_t speed);

// Reports whether the fade reached silence; true while unbound.
bool Audio_IsSongFaded(void);

// Returns the driver's measure while the music is on, else 0.
uint16_t Audio_GetSongMeasure(void);

bool Audio_IsMusicOn(void);

// Stops the song and restarts it unless on is false, as the options menu
// does when the music setting changes.
void Audio_RestartMusic(bool on);

// Binds the driver; nullptr disables FM effects but not music.
void Audio_InitEffects(PMD *pmd);

// Clears the pending priority and hold time, leaving the voice playing.
void Audio_ResetEffects(void);

// Queues an effect for Update; equal or higher priority restarts the hold.
void Audio_PlayEffect(SOUND_EFFECT id);
void Audio_UpdateEffects(void);

// Resets priority and starts playback immediately.
void Audio_ForceEffect(SOUND_EFFECT id);
