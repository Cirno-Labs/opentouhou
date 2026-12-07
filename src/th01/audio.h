#pragma once

// Plays the songs of the MDT files and the sound effects of ZIGOKU.MDE on
// one MDRV driver, and sends its music and effects to the Music and
// Effects groups. Gameplay calls follow the session's music setting; the
// title, options and ending force their music past it.

#include "th01/assets/loaders/data.h"

#include "pc98/mdrv.h"

#include <stddef.h>

// The sound effects of ZIGOKU.MDE, named by where the game plays them; a
// sound that serves unrelated events lists the others.
// clang-format off
typedef enum {
    SOUND_EFFECT_SHOT       = 1,  // The player's shot.
    SOUND_EFFECT_HIT        = 2,  // A card flips; also the bonus digit tick.
    SOUND_EFFECT_BOSS_HIT   = 3,  // The orb hits a boss; also Sariel's debris.
    SOUND_EFFECT_CONFIRM    = 4,  // A route choice confirmed.
    SOUND_EFFECT_MISS       = 5,  // A life lost; also SinGyoku's final defeat.
    SOUND_EFFECT_LASER      = 6,  // A boss laser; also missiles, hazards.
    SOUND_EFFECT_PELLET     = 7,  // A pellet volley; also missiles, shakes.
    SOUND_EFFECT_TELEGRAPH  = 8,  // A boss attack begins; also the bomb.
    SOUND_EFFECT_SHAKE      = 9,  // A screen shake's tick; also the bomb.
    SOUND_EFFECT_GUST       = 10, // Sariel's gust or star petals.
    SOUND_EFFECT_STRIKE     = 11, // The player's strike, slide or deflect.
    SOUND_EFFECT_SPAWN      = 12, // Konngara's snake; also Mima's pillars.
    SOUND_EFFECT_TITLE_TEXT = 14, // A title screen glyph drawn.
    SOUND_EFFECT_ITEM       = 15, // An item picked up; also an extra life.
    SOUND_EFFECT_SHOT_HIT   = 16, // A shot deflects a pellet or hits a boss.
    SOUND_EFFECT_TIME_UP    = 17, // The stage timer runs out.
} SOUND_EFFECT;

// clang-format on

typedef struct {
    // The song that a start played last.
    MUSIC_ID song;
    // Counts the songs started since the program began.
    uint32_t play_count;
} MUSIC;

extern const MUSIC *const g_Music;

// Creates the driver over the songs and effects, which it borrows, and,
// while core audio is open, the live output; without one, Audio_Advance
// advances the driver silently. Allocates from allocator, whose group
// must outlive Audio_ShutdownDriver.
RESULT Audio_InitDriver(
    const ALLOCATOR *allocator, const MDRV_MUSIC *songs, size_t song_count,
    const MDRV_EFFECTS *effects);

// Releases the live output and drops the driver, before Audio_Shutdown.
void Audio_ShutdownDriver(void);

// Advances the driver by 800 samples, once per host tick, and submits
// them through a 20 Hz DC blocker per group and channel, unclipped.
void Audio_Advance(void);

// Selects the song that Audio_StartSong and Audio_ForceStartSong play.
void Audio_LoadSong(MUSIC_ID song);

// Ignored while the session's music setting is off. Fades run at speed
// 1..127.
void Audio_StartSong(void);
void Audio_FadeSong(uint8_t speed);
void Audio_StopSong(void);
void Audio_PlayEffect(SOUND_EFFECT id);

// Act whatever the music setting, for the title, options and ending.
void Audio_ForceStartSong(void);
void Audio_ForceFadeSong(uint8_t speed);
void Audio_ForceStopSong(void);
