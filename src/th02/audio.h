#pragma once

// Keeps PMD and MIDI rendering in step with each frame's measured samples.
// Owns song changes, fades and huuma.efc effect priorities.

#include "th02/assets/loaders/data.h"
#include "th02/input.h"
#include "th02/settings.h"

#include "midi/synth.h"
#include "pc98/pmd.h"

// clang-format off
typedef enum {
    AUDIO_EFFECT_NONE           = -1, // No effect.
    AUDIO_EFFECT_SHOT           = 1,  // The player's shot.
    AUDIO_EFFECT_BOSS_HEAVY_HIT = 2,  // Boss heavy hit; also miss, item drop.
    AUDIO_EFFECT_PATTERN_FIRE   = 3,  // Boss pattern fires; also enemy death.
    AUDIO_EFFECT_HIT            = 4,  // A boss or an enemy hit.
    AUDIO_EFFECT_MIMA_BEAM      = 5,  // Mima's beam.
    AUDIO_EFFECT_PILLAR         = 6,  // Pillar appears; also title flash.
    AUDIO_EFFECT_PILLAR_FALL    = 7,  // Pillar's last phase; also Marisa fan.
    AUDIO_EFFECT_EXTEND         = 8,  // An extra life or bomb.
    AUDIO_EFFECT_ATTACK_START   = 9,  // Boss attack begins; also bomb, summon.
    AUDIO_EFFECT_ATTACK_RELEASE = 10, // Boss attack fires; also dialogue.
    AUDIO_EFFECT_BIT_BLOCK      = 11, // Marisa's bit blocks a hit.
    AUDIO_EFFECT_ITEM           = 13, // Item pickup; also new game start.
    AUDIO_EFFECT_BLAST          = 14, // Boss blast; also the vortex.
    AUDIO_EFFECT_BOMB_1         = 15, // The bomb's first stage.
    AUDIO_EFFECT_BOMB_2         = 16, // The bomb's second stage.
    AUDIO_EFFECT_BOMB_3         = 17, // The bomb's third stage.
    AUDIO_EFFECT_EXPLOSION      = 18, // A boss explosion's first frame.
} AUDIO_EFFECT;

// clang-format on

// Begins a tick with its measured samples, or the fixed interval without
// them. Fails with the first error that the audio calls hit since the
// last Audio_Begin or Audio_End.
RESULT Audio_Begin(const INPUT_TIME_SAMPLE *samples, size_t count);

// Ends the tick; fails as Audio_Begin does.
RESULT Audio_End(void);

// Binds the MMD songs, and the synth settings and files to open them
// with, until the next call. Null songs keep the music on FM.
void Audio_InitMidi(
    const MIDI_ASSETS *songs, const MIDI_SETTINGS *settings, VFS *files);

// Binds the driver and output to the clock and the songs to the player
// until the next call, with the music setting; a null pmd stops both.
// MIDI music that cannot open the synth logs a warning and plays on FM.
void Audio_InitMusic(
    PMD *pmd, PMD_OUTPUT *output, const MUSIC_ASSETS *songs,
    SETTINGS_MUSIC music);

// Reports whether MIDI songs are bound and the synth has not failed.
bool Audio_IsMidiPossible(void);

// Loads song for the driver the music plays on.
void Audio_LoadSong(MUSIC_ID song);

// Loads song for MIDI only, or for FM while MIDI is not possible. The
// song that plays keeps playing.
void Audio_LoadMidiSong(MUSIC_ID song);

// Loads song for FM only.
void Audio_LoadFmSong(MUSIC_ID song);

// Loads GMINIT for MIDI and starts it while the music is on, as each OP
// start does; does nothing while MIDI is not possible.
void Audio_PlayMidiInit(void);

// Starts the loaded song, or stops the music while off or nothing is loaded.
void Audio_StartSong(void);
void Audio_StopSong(void);

// Stops the song while the music is on, then loads and starts song.
void Audio_SwitchSong(MUSIC_ID song);

// Fades the song out at speed 1..127 while the music is on.
void Audio_FadeSong(int8_t speed);

// Reports whether the fade reached silence; true while unbound.
bool Audio_IsSongFaded(void);

// Returns the driver's measure while the music is on, else 0. On MIDI a
// measure is 192 ticks, as th02 asks MMD.
uint16_t Audio_GetSongMeasure(void);

bool Audio_IsMusicOn(void);

// Stops the song and restarts it on the driver of music, as the options
// music setting does. It replays what that driver loaded last.
void Audio_RestartMusic(SETTINGS_MUSIC music);

// Binds the driver; nullptr disables FM effects but not music.
void Audio_InitEffects(PMD *pmd);

// Clears the pending priority and hold time, leaving the voice playing.
void Audio_ResetEffects(void);

// Queues an effect for Update; equal or higher priority restarts the hold.
void Audio_PlayEffect(AUDIO_EFFECT id);
void Audio_UpdateEffects(void);

// Resets priority and starts playback immediately.
void Audio_ForceEffect(AUDIO_EFFECT id);
