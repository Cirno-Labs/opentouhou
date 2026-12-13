#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Records the sound effects and the music changes that a tick asks for;
// the simulation never reads them back. Without a player, as in headless
// runs, they stay recorded and change nothing.

#define SOUND_QUEUE_SIZE 12
// Bounds the pans that one queued sound effect averages.
#define SOUND_PAN_LIMIT 0x80
// The DirectSound pan, in hundredths of a decibel, that a side's sounds
// take towards their side.
#define SOUND_SIDE_PAN 500
#define SOUND_PATH_SIZE 256

// Names the sound effects by their index in the sound table. ECL scripts,
// bullets and the shot tables give these indices as numbers. The UNUSED
// ones lost their th08 sound and play the player shot.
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
    SOUND_EFFECT_SHOT_0_ALT = 15,
    SOUND_EFFECT_LASER_0 = 16,
    SOUND_EFFECT_LASER_1 = 17,
    SOUND_EFFECT_ENEMY_DEATH_BIG = 18,
    SOUND_EFFECT_UNUSED_19 = 19,
    SOUND_EFFECT_DAMAGE = 20,
    SOUND_EFFECT_UNUSED_21 = 21,
    SOUND_EFFECT_SHOT_0_LOUD = 22,
    SOUND_EFFECT_SHOT_1_ALT = 23,
    SOUND_EFFECT_SHOT_2_ALT = 24,
    SOUND_EFFECT_KIRA_0 = 25,
    SOUND_EFFECT_KIRA_1 = 26,
    SOUND_EFFECT_KIRA_2 = 27,
    SOUND_EFFECT_EXTEND = 28,
    SOUND_EFFECT_UNUSED_29 = 29,
    SOUND_EFFECT_GRAZE = 30,
    SOUND_EFFECT_POWER_UP = 31,
    SOUND_EFFECT_GRAZE_QUIET = 32,
    SOUND_EFFECT_KIRA_0_LOUD = 33,
    SOUND_EFFECT_PAUSE = 34,
    SOUND_EFFECT_CARD_GET = 35,
    SOUND_EFFECT_UNUSED_36 = 36,
    SOUND_EFFECT_DAMAGE_1 = 37,
    SOUND_EFFECT_TIMEOUT_2 = 38,
    SOUND_EFFECT_INVALID = 39,
    SOUND_EFFECT_SLASH = 40,
    SOUND_EFFECT_SLASH_QUIET = 41,
    SOUND_EFFECT_OK_LOUD = 42,
    SOUND_EFFECT_CHARGE_0 = 43,
    SOUND_EFFECT_CHARGE_1 = 44,
    SOUND_EFFECT_EX_ATTACK = 45,
    SOUND_EFFECT_ERASE = 46,
    SOUND_EFFECT_GO_SPELL = 47,
    SOUND_EFFECT_LIFE = 48,
    SOUND_EFFECT_PLAYER_DEAD = 49,
    SOUND_EFFECT_CHARGE_UP = 50,
    SOUND_EFFECT_WARNING = 51,
    SOUND_EFFECT_TIME_STOP = 52,
    SOUND_EFFECT_CARD_LOUD = 53,
    SOUND_EFFECT_COUNT = 54,
} SOUND_EFFECT;

typedef enum {
    SOUND_MUSIC_KEEP,
    SOUND_MUSIC_PLAY,
    SOUND_MUSIC_STOP,
} SOUND_MUSIC_CHANGE;

typedef enum {
    SOUND_PAUSE_KEEP,
    SOUND_PAUSE_MUSIC,
    SOUND_RESUME_MUSIC,
} SOUND_PAUSE_CHANGE;

typedef enum {
    SOUND_FADE_KEEP,
    SOUND_FADE_OUT,
    SOUND_FADE_IN,
    SOUND_FADE_DOWN,
    SOUND_FADE_UP,
} SOUND_FADE_CHANGE;

typedef struct {
    // Holds the sound effects to play, in order, and -1 after the last.
    int32_t queue[SOUND_QUEUE_SIZE];
    // Hold the sum and the number of the pans that each queued sound
    // effect was queued with, up to SOUND_PAN_LIMIT of them. A pan counts
    // hundredths of a decibel that the left channel loses when positive and
    // the right channel when negative, as DirectSound's.
    int32_t pan_sums[SOUND_QUEUE_SIZE];
    int32_t pan_counts[SOUND_QUEUE_SIZE];
    SOUND_MUSIC_CHANGE music;
    // Holds the path of SOUND_MUSIC_PLAY with the extension "wav", such as
    // "bgm/th09_01.wav".
    char music_path[SOUND_PATH_SIZE];
    // Asks for a fade over fade_seconds, after the music change.
    SOUND_FADE_CHANGE fade;
    float fade_seconds;
    // Asks for a pause or a resume, after the fade.
    SOUND_PAUSE_CHANGE pause;
} SOUND_EVENTS;

#define SOUND_BGM_NAME_SIZE 16
#define SOUND_PIECE_COUNT 19

// Holds a piece of music that the menus and the scripts start by its id.
typedef struct {
    int32_t id;
    // Holds the MIDI file, such as "th09_00.mid"; Sound_PlayMusic plays
    // the wave file of the same name.
    const char *path;
    // Holds an index that the gui reads, or -1.
    int32_t gui_index;
    // Holds the index of the piece in the music room's heard list.
    int32_t heard;
} SOUND_PIECE;

typedef struct {
    // Holds the file name that finds the track, such as "th09_01.wav".
    char name[SOUND_BGM_NAME_SIZE];
    // Counts bytes from the start of thbgm.dat.
    uint32_t offset;
    uint32_t size;
    // Count bytes from the start of the track.
    int32_t loop_start;
    int32_t loop_end;
    // Holds the track's WAVEFORMATEX.
    uint16_t format_tag;
    uint16_t channels;
    uint32_t sample_rate;
    uint16_t block_align;
    uint16_t bits_per_sample;
} SOUND_BGM_TRACK;

typedef struct {
    SOUND_BGM_TRACK *tracks;
    int32_t count;
    const ALLOCATOR *allocator;
} SOUND_BGM_LIST;

extern const SOUND_EVENTS *const g_SoundEvents;

// Empties the queue and drops the music change, the fade and the pause.
void Sound_Reset(void);

// Queues sound effect sound with a pan of 0, or adds that pan to the
// sound when it is queued already; it plays at the average pan, from the
// start again if it plays already. While g_Settings->sound is off, queued
// effects wait and play once it is on. A full queue ignores a new sound. An
// index from SOUND_EFFECT_COUNT to 0x7f takes a place in the queue and
// plays nothing; a negative index or a larger one is ignored.
void Sound_PlayEffect(int32_t sound);

// Queues sound effect sound as Sound_PlayEffect does, with the pan of
// position x across a side's playfield: from -1000 at -144, the left
// edge, to 1000 at 144, cut towards 0.
void Sound_PlayEffectAt(int32_t sound, float x);

// Queues sound effect sound as Sound_PlayEffect does, with pan, a
// DirectSound pan in hundredths of a decibel, as SOUND_SIDE_PAN.
void Sound_PlayEffectPanned(int32_t sound, int32_t pan);

// Asks for the track named as path with "wav" over the three bytes
// after its last dot, which replaces the music that plays and its fade,
// and drops a fade, pause or resume asked for earlier in the tick. A path
// without a dot, or one that does not fit in SOUND_PATH_SIZE, is ignored.
// A track plays its first loop_end bytes, then repeats loop_start to
// loop_end; a loop_end of 0 plays nothing. With g_Settings->music off,
// the music functions change nothing.
void Sound_PlayMusic(const char *path);

// Asks for the music to stop, and drops a fade, pause or resume asked for
// earlier in the tick.
void Sound_StopMusic(void);

// Ask for the music to pause or to resume where it is. The later call in
// a tick wins.
void Sound_PauseMusic(void);
void Sound_ResumeMusic(void);

// Asks for the music to fade out over seconds, down by 50 dB, and then
// stop. A fade moves linearly in decibels per tick, also while paused, and
// replaces the fade that runs. The seconds stretch by 1 / GameTime_GetSpeed
// while the game runs slow, and are cut to whole seconds. After
// Sound_StopMusic in the same tick, does nothing.
void Sound_FadeOutMusic(float seconds);

// Ask for the music to fade over seconds, cut to whole ticks: in from
// 100 dB down, starting the climb at 50 dB down; down by 10 dB from where
// it is; up from 10 dB down. In and up stop one step short of full
// volume. After Sound_StopMusic in the same tick, do nothing.
void Sound_FadeInMusic(float seconds);
void Sound_FadeDownMusic(float seconds);
void Sound_FadeUpMusic(float seconds);

// Returns the piece with id, or nullptr when there is none.
const SOUND_PIECE *Sound_FindPiece(int32_t id);

// Reads the entries of thbgm.fmt up to the one with an empty name, with
// tracks from allocator. A list without that end entry, or with no track,
// is a failure.
RESULT Sound_LoadBgmList(
    READER *reader, const ALLOCATOR *allocator, SOUND_BGM_LIST *out);

void Sound_FreeBgmList(SOUND_BGM_LIST *list);

// Returns the index of the track named as the file name of path, after its
// last '/' or '\', or 0 when no track has that name.
int32_t Sound_FindBgmTrack(const SOUND_BGM_LIST *list, const char *path);

// Loads the sound effects (the archive's wave files, AUDIO_GROUP_EFFECTS)
// and the track list (bgm/thbgm.fmt, AUDIO_GROUP_MUSIC); MIDI is not
// ported. Without an initialized
// core/audio, reports failure, and every other function does nothing but
// clear the events. When a sound effect file is missing or is not a wave
// file, plays no sound effect at all; when the track list cannot be read,
// plays no music. Either reports failure.
RESULT Sound_Init(void);

// Plays the events of the tick that ran and clears them: steps the fade,
// applies the music change, the fade and the pause asked for and a
// changed g_Settings->bgm_volume, and plays the queued sound effects.
// Music starts once its first audio is ready.
void Sound_Update(void);

// Stops the music and releases the sound effects and the track list.
void Sound_Shutdown(void);
