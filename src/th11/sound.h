#pragma once

#include "core/base/memory.h"
#include "core/base/result.h"
#include "core/io/reader.h"

#include <stdint.h>

// Records effect and music requests made by the simulation. Owns the host
// player that consumes them outside the game tick.

#define SOUND_QUEUE_SIZE 12
#define SOUND_PAN_LIMIT 128
#define SOUND_PATH_SIZE 256
#define SOUND_MUSIC_QUEUE_SIZE 31
#define SOUND_PREPARED_COUNT 16
#define SOUND_BGM_NAME_SIZE 16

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

typedef struct {
    // Selects the ordered music operation.
    SOUND_MUSIC_CHANGE kind;
    // Selects a prepared slot, or -1 for direct-path playback.
    int32_t slot;
    // Holds the requested filename with its wave extension.
    char path[SOUND_PATH_SIZE];
    // Counts seconds before conversion to whole fade frames.
    float fade_seconds;
} SOUND_COMMAND;

typedef struct {
    // Holds effect IDs in order, followed by -1 after the last.
    int32_t queue[SOUND_QUEUE_SIZE];
    // Holds wrapped sums of DirectSound pan contributions.
    int32_t pan_sums[SOUND_QUEUE_SIZE];
    // Counts contributions, or -1 to stop the queued effect.
    int32_t pan_counts[SOUND_QUEUE_SIZE];
    // Holds music operations in request order.
    SOUND_COMMAND commands[SOUND_MUSIC_QUEUE_SIZE];
    // Counts pending music operations.
    int32_t command_count;
} SOUND_EVENTS;

typedef struct {
    // Holds the file name that finds the track, such as "th11_01.wav".
    char name[SOUND_BGM_NAME_SIZE];
    // Counts bytes from the start of thbgm.dat.
    uint32_t offset;
    // Counts stored bytes in the archive.
    uint32_t size;
    // Count bytes from the start of the track.
    int32_t loop_start;
    // Marks the loop end in bytes.
    int32_t loop_end;
    // Identifies the sample encoding in WAVEFORMATEX.
    uint16_t format_tag;
    // Counts PCM channels.
    uint16_t channels;
    // Counts sample frames per second.
    uint32_t sample_rate;
    // Counts bytes in one sample frame.
    uint16_t block_align;
    // Counts bits in one PCM sample.
    uint16_t bits_per_sample;
} SOUND_BGM_TRACK;

typedef struct {
    // Owns the decoded track records.
    SOUND_BGM_TRACK *tracks;
    // Counts track records.
    int32_t count;
    // Releases the track records.
    const ALLOCATOR *allocator;
} SOUND_BGM_LIST;

extern const SOUND_EVENTS *const g_SoundEvents;

// Clears pure requests without releasing host resources.
void Sound_Reset(void);

// Queues an effect, averaging at most SOUND_PAN_LIMIT pans per ID.
// IDs 56..127 occupy a slot without playback; other invalid IDs are ignored.
void Sound_PlayEffect(int32_t sound);

// Converts x to a DirectSound pan by multiplying by 1000 and dividing by 192.
void Sound_PlayEffectAt(int32_t sound, float x);

// Queues a stop for an effect without accessing an invalid buffer.
void Sound_StopEffect(int32_t sound);

// Queues a prepared selection in slot 0..15, replacing its previous selection.
// Keeps the file-backed player's current music playing until a play request.
// Preload mode stops current music before preparing even an unchanged
// selection. Paths without a dot or room for the wave extension are ignored.
void Sound_PrepareMusic(int32_t slot, const char *path);

void Sound_PlayPreparedMusic(int32_t slot);
void Sound_PlayMusic(const char *path);
void Sound_StopMusic(void);
void Sound_PauseMusic(void);
void Sound_ResumeMusic(void);

// Stretches by nonzero game speed at or below one, then truncates seconds.
void Sound_FadeOutMusic(float seconds);

// Queue fades with whole-frame durations and no initial volume write.
void Sound_FadeInMusic(float seconds);
void Sound_FadeDownMusic(float seconds);
void Sound_FadeUpMusic(float seconds);

// Queues the options menu's volume refresh using the current music percent.
void Sound_RefreshMusicVolume(void);

// Reads 52-byte records to the first empty name; reports malformed lists.
RESULT Sound_LoadBgmList(
    READER *reader, const ALLOCATOR *allocator, SOUND_BGM_LIST *out);

void Sound_FreeBgmList(SOUND_BGM_LIST *list);

// Matches after the last slash, or the last backslash without a slash.
// Returns track zero when no name matches.
int32_t Sound_FindBgmTrack(const SOUND_BGM_LIST *list, const char *path);

// Loads host effects and metadata, preserving requests on success or failure.
// Selects file-backed or preloaded music from the preload_music setting.
// Requires core/audio; shutdown is safe after partial initialization.
RESULT Sound_Init(void);

// Consumes requests outside simulation, retaining asynchronous command order.
void Sound_Update(void);

// Releases host resources without clearing pure requests.
void Sound_Shutdown(void);
