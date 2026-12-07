#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Records the sound effects and the music changes that a tick asks for.
// The simulation writes these events and never reads them back.
// Sound_Update plays them through core/audio after the tick and clears
// them. Without a player, as in headless runs, they stay recorded and
// change nothing.
//
// Sound effects come from the wave files in data/wav. Each entry of the
// sound table plays one of them at its own volume, in AUDIO_GROUP_EFFECTS.
// An entry queued again while it plays starts again from the beginning.
//
// Music streams in AUDIO_GROUP_MUSIC from the wave file that has the
// path of the play event with the extension "wav": "bgm/th06_01.mid"
// plays "bgm/th06_01.wav". The .pos file with the same name holds the loop
// as two 32-bit sample frame positions, start and end. The music plays
// up to the end, then repeats from the start. Without a .pos file, the
// whole file repeats. The original can also play its music as MIDI,
// which is not ported: a configuration that selects MIDI in the original
// plays these wave files instead.
//
// g_Settings->sound off plays no sound effects and starts no music.
// g_Settings->music off starts, stops and fades no music, as the original
// ignores its music calls in that mode.
//
// A fade lowers the volume a little each tick, linearly in decibels, by
// 50 dB over its length, and then stops the music.

#define SOUND_QUEUE_SIZE 3
#define SOUND_PATH_SIZE 256

// Names the sound effects by their index in the sound table. ECL scripts
// and the player's shot tables give these indices as numbers.
typedef enum {
    SOUND_EFFECT_PLAYER_SHOT = 0,
    SOUND_EFFECT_PLAYER_SHOT_QUIET = 1,
    SOUND_EFFECT_ENEMY_DEATH_0 = 2,
    SOUND_EFFECT_ENEMY_DEATH_1 = 3,
    SOUND_EFFECT_PLAYER_DEATH = 4,
    SOUND_EFFECT_POWER_0 = 5,
    SOUND_EFFECT_POWER_1 = 6,
    SOUND_EFFECT_SHOT_0 = 7,
    SOUND_EFFECT_SHOT_1 = 8,
    SOUND_EFFECT_SHOT_2 = 9,
    SOUND_EFFECT_OK = 10,
    SOUND_EFFECT_CANCEL = 11,
    SOUND_EFFECT_SELECT = 12,
    SOUND_EFFECT_GUN = 13,
    SOUND_EFFECT_CARD = 14,
    SOUND_EFFECT_SHOT_0_LOUD = 15,
    SOUND_EFFECT_LASER_0 = 16,
    SOUND_EFFECT_LASER_1 = 17,
    SOUND_EFFECT_ENEMY_DEATH_BIG = 18,
    SOUND_EFFECT_SPARK = 19,
    SOUND_EFFECT_DAMAGE = 20,
    SOUND_EFFECT_ITEM = 21,
    SOUND_EFFECT_SHOT_0_QUIET = 22,
    SOUND_EFFECT_SHOT_1_QUIET = 23,
    SOUND_EFFECT_SHOT_2_QUIET = 24,
    SOUND_EFFECT_KIRA_0 = 25,
    SOUND_EFFECT_KIRA_1 = 26,
    SOUND_EFFECT_KIRA_2 = 27,
    SOUND_EFFECT_EXTEND = 28,
    SOUND_EFFECT_TIMEOUT = 29,
    SOUND_EFFECT_GRAZE = 30,
    SOUND_EFFECT_POWER_UP = 31,
    SOUND_EFFECT_COUNT = 32,
} SOUND_EFFECT;

typedef enum {
    SOUND_MUSIC_KEEP,
    SOUND_MUSIC_PLAY,
    SOUND_MUSIC_STOP,
} SOUND_MUSIC_CHANGE;

typedef struct {
    // Holds the sound effects to play, in order, and -1 after the last.
    int32_t queue[SOUND_QUEUE_SIZE];
    SOUND_MUSIC_CHANGE music;
    // Holds the path of SOUND_MUSIC_PLAY as the data names it, such as
    // "bgm/th06_01.mid".
    char music_path[SOUND_PATH_SIZE];
    // Asks for a fade out over fade_seconds, after the music change.
    bool fade_out;
    float fade_seconds;
} SOUND_EVENTS;

extern const SOUND_EVENTS *const g_SoundEvents;

// Empties the queue and drops the music change and the fade.
void Sound_Reset(void);

// Queues sound effect sound, unless it is queued already or the queue is
// full. An index from SOUND_EFFECT_COUNT to 0x7f takes a place in the queue and
// plays nothing; a negative index or a larger one is ignored.
void Sound_PlayEffect(int32_t sound);

// Asks for the music at path, which replaces the music that plays, and
// drops a fade asked for earlier in the tick. A path that does not fit in
// SOUND_PATH_SIZE is ignored.
void Sound_PlayMusic(const char *path);

// Asks for the music to stop, and drops a fade asked for earlier in the
// tick.
void Sound_StopMusic(void);

// Asks for the music to fade out over seconds and then stop. After
// Sound_StopMusic in the same tick, does nothing.
void Sound_FadeOutMusic(float seconds);

// Loads the sound effects. Without an initialized core/audio, reports
// failure, and every other function does nothing but clear the events.
// When a sound effect file is missing or is not a wave file, reports
// failure and plays no sound effect at all, but the music still plays.
RESULT Sound_Init(void);

// Plays the events of the tick that ran, then clears them: steps the fade,
// applies the music change and the fade asked for, and plays the queued
// sound effects. Music starts once its first audio is ready.
void Sound_Update(void);

// Stops the music and releases the sound effects.
void Sound_Shutdown(void);
