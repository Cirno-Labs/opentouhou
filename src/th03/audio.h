#pragma once

// Plays scene music and sound effects by priority over the PMD driver.
// Native music uses FM; effects remain available while music is off.

#include "th03/assets/loaders/data.h"

#include "core/vfs.h"
#include "midi/synth.h"
#include "pc98/pmd.h"

// Effects are named by their game events; shared sounds list the other
// events. No caller plays 4, 11 or 12.
// clang-format off
typedef enum {
    AUDIO_EFFECT_NONE           = -1, // No effect.
    AUDIO_EFFECT_SHOT           = 1,  // The player's shot; also Ellen's charge.
    AUDIO_EFFECT_KNOCKBACK      = 2,  // A player is hit and knocked back.
    AUDIO_EFFECT_PATTERN_FIRE   = 3,  // Boss pattern fires; also enemy death.
    AUDIO_EFFECT_EXPLOSION      = 5,  // A boss explosion; also Rikako's and
                                      // Yumemi's bombs.
    AUDIO_EFFECT_CHARGE_START   = 6,  // Marisa's or Kotohime's charge starts.
    AUDIO_EFFECT_BURST          = 7,  // Hyper starts; also Yumemi's charge
                                      // and extra attack burst.
    AUDIO_EFFECT_EXTEND         = 8,  // An extra life.
    AUDIO_EFFECT_CHARGING       = 9,  // The charged gauge reaches 384.
    AUDIO_EFFECT_ATTACK_RELEASE = 10, // Boss pattern fires; also bomb shakes,
                                      // Ellen's and Mima's extra attacks.
    AUDIO_EFFECT_MIMA_CHARGE    = 13, // Mima's charge fires a shot.
    AUDIO_EFFECT_DEFEAT         = 14, // A player's defeat explosion starts.
    AUDIO_EFFECT_CHARGE_FIRE    = 15, // Chiyuri's or Yumemi's charge fires.
    AUDIO_EFFECT_RUMBLE         = 16, // A boss appears; also bomb shakes.
    AUDIO_EFFECT_ELLEN_BOMB     = 17, // Ellen's bomb starts.
    AUDIO_EFFECT_BOMB           = 18, // A bomb starts; also a boss launches.
    AUDIO_EFFECT_WARNING        = 19, // A boss attack warning flashes.
    AUDIO_EFFECT_LASER          = 20, // Marisa's or Chiyuri's extra laser.
    AUDIO_EFFECT_PAUSE          = 21, // The pause menu opens or closes.
} AUDIO_EFFECT;
// clang-format on

// Binds preloaded songs and the FM driver. Null disables music controls.
void Audio_InitMusic(
    PMD *pmd, PMD_OUTPUT *output, const MUSIC_ASSETS *songs, bool on);

// Opens MIDI for the songs that a mod gives a .mid, on the synth that
// settings choose, when core audio is initialized. settings and files must
// stay valid until the next call; nullptr settings closes MIDI.
void Audio_InitMidi(const MIDI_SETTINGS *settings, VFS *files);

// Advances synthesis and fade observations to elapsed nanoseconds from
// the sampled host origin. Repeated or earlier times do not advance twice.
RESULT Audio_Advance(uint64_t elapsed_nanoseconds);

// Loads a song even while music is off. Stop before replacing a playing song.
void Audio_LoadSong(MUSIC_ID song);
void Audio_StartSong(void);
void Audio_StopSong(void);
void Audio_SwitchSong(MUSIC_ID song);

// Applies each options toggle in call order, restarting the loaded song.
// A toggle leaves MIDI.
void Audio_RestartMusic(bool on);

// Fades at speed 1..127.
void Audio_FadeSong(int8_t speed);
bool Audio_IsSongFaded(void);

// Reports enabled FM music and its deterministic driver measure.
bool Audio_IsMusicOn(void);
uint16_t Audio_GetSongMeasure(void);

// Binds the driver and resets effect priority. Null disables effects.
void Audio_InitEffects(PMD *pmd);

// Clears the pending priority and hold time without stopping the voice.
void Audio_ResetEffects(void);

// Selects an effect; equal priority restarts its hold. Playback starts in
// UpdateEffects.
void Audio_PlayEffect(AUDIO_EFFECT id);
void Audio_UpdateEffects(void);

// Plays a script effect immediately, without changing battle priority.
void Audio_PlayEffectNow(uint8_t id);
