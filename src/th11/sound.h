#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Records the sound effects and the music changes that a tick asks for;
// the simulation never reads them back. Sound_Update plays them after the
// tick. Without a player, as in headless runs, they change nothing.

#define SOUND_QUEUE_SIZE 12
// Bounds the pans that one queued sound effect averages.
#define SOUND_PAN_LIMIT 0x80
#define SOUND_PATH_SIZE 256
// Bounds the music changes one tick asks for; later ones are dropped.
#define SOUND_MUSIC_QUEUE_SIZE 31
// Counts the slots that hold a prepared track.
#define SOUND_PREPARED_COUNT 16
#define SOUND_BGM_NAME_SIZE 16

// Names the sound effects by their index in the sound table.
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
    SOUND_EFFECT_DAMAGE = 19,
    SOUND_EFFECT_ITEM = 20,
    SOUND_EFFECT_SHOT_0_LOUD = 21,
    SOUND_EFFECT_SHOT_1_ALT = 22,
    SOUND_EFFECT_SHOT_2_ALT = 23,
    SOUND_EFFECT_KIRA_0 = 24,
    SOUND_EFFECT_KIRA_1 = 25,
    SOUND_EFFECT_KIRA_2 = 26,
    SOUND_EFFECT_TIMEOUT = 27,
    SOUND_EFFECT_GRAZE = 28,
    SOUND_EFFECT_POWER_UP = 29,
    SOUND_EFFECT_GRAZE_QUIET = 30,
    SOUND_EFFECT_KIRA_0_LOUD = 31,
    SOUND_EFFECT_PAUSE = 32,
    SOUND_EFFECT_CARD_GET = 33,
    SOUND_EFFECT_OPTION = 34,
    SOUND_EFFECT_DAMAGE_1 = 35,
    SOUND_EFFECT_TIMEOUT_2 = 36,
    SOUND_EFFECT_INVALID = 37,
    SOUND_EFFECT_SLASH = 38,
    SOUND_EFFECT_SLASH_QUIET = 39,
    SOUND_EFFECT_OK_LOUD = 40,
    SOUND_EFFECT_CHARGE_0 = 41,
    SOUND_EFFECT_CHARGE_1 = 42,
    SOUND_EFFECT_HINT = 43,
    SOUND_EFFECT_EXTEND = 44,
    SOUND_EFFECT_CARD_GET_LOUD = 45,
    SOUND_EFFECT_WATER = 46,
    SOUND_EFFECT_WARP_LEFT = 47,
    SOUND_EFFECT_WARP_RIGHT = 48,
    SOUND_EFFECT_NEP_00 = 49,
    SOUND_EFFECT_MISSILE = 50,
    SOUND_EFFECT_BONUS = 51,
    SOUND_EFFECT_BONUS_2 = 52,
    SOUND_EFFECT_CAT_01 = 53,
    SOUND_EFFECT_ENEMY_DEATH_2 = 54,
    SOUND_EFFECT_ALERT = 55,
    SOUND_EFFECT_COUNT = 56,
} SOUND_EFFECT;

// Names a music change, one for each music function.
typedef enum {
    SOUND_MUSIC_PREPARE,
    SOUND_MUSIC_PLAY,
    SOUND_MUSIC_STOP,
    SOUND_MUSIC_PAUSE,
    SOUND_MUSIC_RESUME,
    SOUND_MUSIC_FADE_OUT,
    SOUND_MUSIC_FADE_IN,
    SOUND_MUSIC_FADE_DOWN,
    SOUND_MUSIC_FADE_UP,
    SOUND_MUSIC_VOLUME,
} SOUND_MUSIC_CHANGE;

// Holds one music change.
typedef struct {
    SOUND_MUSIC_CHANGE kind;
    // Holds the prepared slot, or -1 for a change that names its path.
    int32_t slot;
    // Holds the path with the extension "wav", such as "bgm/th11_01.wav".
    char path[SOUND_PATH_SIZE];
    // Holds a fade's length in seconds.
    float fade_seconds;
} SOUND_COMMAND;

typedef struct {
    // Holds the sound effects to play, in order, and -1 after the last.
    int32_t queue[SOUND_QUEUE_SIZE];
    // Holds the sum of the pans each queued sound effect was queued with,
    // in DirectSound's hundredths of a decibel.
    int32_t pan_sums[SOUND_QUEUE_SIZE];
    // Counts the pans in pan_sums, up to SOUND_PAN_LIMIT, or holds -1 to
    // stop the sound effect instead.
    int32_t pan_counts[SOUND_QUEUE_SIZE];
    // Holds the music changes in the order asked.
    SOUND_COMMAND commands[SOUND_MUSIC_QUEUE_SIZE];
    int32_t command_count;
} SOUND_EVENTS;

typedef struct {
    // Holds the file name that finds the track, such as "th11_01.wav".
    char name[SOUND_BGM_NAME_SIZE];
    // Counts bytes from the start of thbgm.dat.
    uint32_t offset;
    uint32_t size;
    // Counts bytes from the start of the track.
    int32_t loop_start;
    // Counts bytes from the start of the track.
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
    // Holds the allocator that tracks came from.
    const ALLOCATOR *allocator;
} SOUND_BGM_LIST;

extern const SOUND_EVENTS *const g_SoundEvents;

// Empties the effect queue and the music changes.
void Sound_Reset(void);

// Queues sound effect sound with a pan of 0, or adds that pan to the
// sound when it is queued already; it plays at the average pan. An index
// from SOUND_EFFECT_COUNT to 0x7f takes a place in the queue and plays
// nothing; a negative index or a larger one is ignored.
void Sound_PlayEffect(int32_t sound);

// Queues sound effect sound as Sound_PlayEffect does, with the pan of
// playfield position x: from -1000 at -192, the left edge, to 1000 at 192,
// cut towards 0.
void Sound_PlayEffectAt(int32_t sound, float x);

// Queues sound effect sound to stop instead of playing.
void Sound_StopEffect(int32_t sound);

// Asks for the track named as path to be prepared in slot, from 0 to
// SOUND_PREPARED_COUNT - 1, in place of the slot's track. Paths are
// turned to "wav" as in Sound_PlayMusic. With preload_music set, the music
// that plays stops and the track is read whole, even when the slot holds
// it already; otherwise the music plays on until the next play.
void Sound_PrepareMusic(int32_t slot, const char *path);

// Asks for the track prepared in slot to play from its start.
void Sound_PlayPreparedMusic(int32_t slot);

// Asks for the track named as path with "wav" over the three bytes after
// its last dot, which replaces the music that plays. A path without a
// dot, or one that does not fit in SOUND_PATH_SIZE, is ignored.
void Sound_PlayMusic(const char *path);

void Sound_StopMusic(void);

// Ask for the music to pause or to resume where it is, with the music
// setting on wave.
void Sound_PauseMusic(void);
void Sound_ResumeMusic(void);

// Asks for the music to fade out over seconds, down by 50 dB, and then
// stop. Below full game speed, seconds is divided by the speed. Either way
// it is cut to whole seconds.
void Sound_FadeOutMusic(float seconds);

// Ask for the music to fade over seconds, cut to whole frames: in from
// 50 dB down, down by 10 dB, or up from 10 dB down.
void Sound_FadeInMusic(float seconds);
void Sound_FadeDownMusic(float seconds);
void Sound_FadeUpMusic(float seconds);

// Asks for the music volume to follow g_Settings->bgm_volume.
void Sound_RefreshMusicVolume(void);

// Reads the entries of thbgm.fmt up to the one with an empty name, with
// tracks from allocator. A list without that end entry, or with no track,
// is a failure.
RESULT Sound_LoadBgmList(
    READER *reader, const ALLOCATOR *allocator, SOUND_BGM_LIST *out);
void Sound_FreeBgmList(SOUND_BGM_LIST *list);

// Returns the index of the track named as the file name of path, after its
// last '/', or its last '\' when it has no '/'. Returns 0 when no track has
// that name.
int32_t Sound_FindBgmTrack(const SOUND_BGM_LIST *list, const char *path);

// Loads the sound effects and the track list (bgm/thbgm.fmt), and reads
// preload_music from the settings; MIDI is not ported. Without an
// initialized core/audio, reports failure, and every other function does
// nothing but clear the requests. A missing sound effect turns off all
// sound effects, an unreadable track list all music; either reports
// failure. Keeps the requests of the tick either way.
RESULT Sound_Init(void);

// Plays the sound effects and applies the music changes of the tick that
// ran. A change that waits for its track to load holds back those after
// it until a later call.
void Sound_Update(void);

// Stops the music and releases the sound effects and the track list,
// keeping the requests. Safe after a Sound_Init that failed.
void Sound_Shutdown(void);
