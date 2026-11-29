#pragma once

// The game's audio output: one stream in which the PMD music and the sound
// effects share the music group, as they share one FM chip in the
// original; the clock that keeps PMD's rendering in step with each
// frame's measured samples; the music fade a scene polls before it
// switches songs; and the sound effects of huuma.efc, named by where the
// game plays them (a sound that serves unrelated events lists the
// others), queued to PMD by priority.

#include "th02/input.h"

#include "pc98/pmd.h"

typedef struct GAME_AUDIO GAME_AUDIO;

typedef struct {
    uint32_t phase;
    uint8_t timer_a;
    uint8_t volume;
    uint8_t speed;
} MUSIC_FADE;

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

// Creates the game's audio output, sharing AUDIO_GROUP_MUSIC between music
// and effects; requires initialized core audio.
RESULT Audio_Prepare(const ALLOCATOR *allocator, GAME_AUDIO **out);

// Renders frames of music and effects; a null output advances them
// silently.
RESULT Audio_Render(GAME_AUDIO *output, PMD *pmd, size_t frames);

// Frees the output before Audio_Shutdown and its allocator; accepts null.
void Audio_Free(GAME_AUDIO *output);

// The render call the clock makes each tick; tests swap it for a double
// to avoid a real audio device.
extern RESULT (*g_AudioRenderClock)(
    GAME_AUDIO *output, PMD *pmd, size_t frames);

// Starts the fade clock at 48000 Hz with Timer A=0.
void Audio_InitFade(MUSIC_FADE *fade);

// Sets full volume and stops the fade, keeping the clock's phase.
void Audio_ClearFade(MUSIC_FADE *fade);

// Sets attenuation 255 and stops the fade, keeping the clock's phase.
void Audio_MuteFade(MUSIC_FADE *fade);

// Advances by frames 48000-Hz samples, fading every eighth A count; the
// fade speed clears only past 255, not at it.
void Audio_AdvanceFade(MUSIC_FADE *fade, uint32_t frames);

// Starts a fade at speed 1..127.
void Audio_FadeOut(MUSIC_FADE *fade, uint8_t speed);

// Reports whether attenuation reached 255.
bool Audio_FadeDone(const MUSIC_FADE *fade);

// Binds the driver, output and music fade until the next Init; output may
// be null.
void Audio_InitClock(PMD *pmd, GAME_AUDIO *output, MUSIC_FADE *fade);

// Begins a tick with its measured samples, valid during the tick; without
// them the tick takes the fixed interval.
void Audio_Begin(const INPUT_TIME_SAMPLE *samples, size_t count);
void Audio_Advance(INPUT_TIME_KIND kind);

// Advances to the next measured effect call, using its entry sample, else
// its completion sample.
void Audio_Effect(PMD *pmd);
void Audio_End(void);

bool Audio_Failed(void);
RESULT Audio_TakeError(void);

// Binds the driver; nullptr disables FM effects but not music.
void Audio_InitEffects(PMD *pmd);

// Clears the pending priority and hold time, leaving the voice playing.
void Audio_ResetEffects(void);

// Queues an effect for Update; equal or higher priority restarts the hold.
void Audio_PlayEffect(SOUND_EFFECT id);
void Audio_UpdateEffects(void);

// Resets priority and starts playback immediately.
void Audio_ForceEffect(SOUND_EFFECT id);
