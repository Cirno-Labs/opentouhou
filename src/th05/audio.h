#pragma once

#include "th05/session.h"

#include "core/vfs.h"
#include "pc98/pmd.h"

// clang-format off
typedef enum {
    AUDIO_EFFECT_NONE           = -1, // No effect.
    AUDIO_EFFECT_SHOT           = 1,  // The player's shot; also a menu step.
    AUDIO_EFFECT_MISS           = 2,  // The player is hit.
    AUDIO_EFFECT_PATTERN_FIRE   = 3,  // A pattern fires; also enemy death.
    AUDIO_EFFECT_HIT            = 4,  // A boss part takes damage.
    AUDIO_EFFECT_LASER          = 5,  // A laser is shot.
    AUDIO_EFFECT_LASER_BEAM     = 6,  // A laser widens.
    AUDIO_EFFECT_EXTEND         = 7,  // An extra life.
    AUDIO_EFFECT_GATHER         = 8,  // A boss charges before a pattern.
    AUDIO_EFFECT_BLAST          = 9,  // A bomb's blast; also a heavy volley.
    AUDIO_EFFECT_INVINCIBLE_HIT = 10, // A shot hits an invincible target.
    AUDIO_EFFECT_ITEM           = 11, // Item pickup; also a menu choice.
    AUDIO_EFFECT_PHASE_END      = 12, // A boss or a midboss explodes.
    AUDIO_EFFECT_BOMB           = 13, // The player's bomb; also a boss entry.
    AUDIO_EFFECT_VOLLEY         = 15, // A dense boss volley.
} AUDIO_EFFECT;

// clang-format on

// Songs, each named by its file base.
typedef enum {
    MUSIC_OP, // Title, menus and the music room.
    MUSIC_ST00, // Stage 1.
    MUSIC_ST00B, // Stage 1 boss.
    MUSIC_ST01, // Stage 2.
    MUSIC_ST01B, // Stage 2 boss.
    MUSIC_ST02, // Stage 3.
    MUSIC_ST02B, // Stage 3 boss.
    MUSIC_ST03, // Stage 4.
    MUSIC_ST03B, // A stage 4 boss theme.
    MUSIC_ST03C, // A stage 4 boss theme.
    MUSIC_ST03D, // A stage 4 boss theme.
    MUSIC_ST04, // Stage 5.
    MUSIC_ST04B, // Stage 5 boss.
    MUSIC_ST05, // Stage 6.
    MUSIC_ST05B, // Stage 6 boss.
    MUSIC_ST06, // Extra stage.
    MUSIC_ST06B, // Extra boss.
    MUSIC_ED00, // An ending theme.
    MUSIC_ED01, // An ending theme.
    MUSIC_ED02, // An ending theme.
    MUSIC_EXED, // The extra ending's cast roll.
    MUSIC_STAFF, // Staff roll.
    MUSIC_NAME, // Name entry and the score list.
    MUSIC_LOGO, // The startup logo; FM26 only.
    MUSIC_COUNT,
} MUSIC_ID;

typedef enum {
    MUSIC_OFF,
    MUSIC_FM26,
    MUSIC_FM86,
} MUSIC_MODE;

typedef enum {
    EFFECTS_OFF,
    EFFECTS_FM,
    EFFECTS_BEEP,
} EFFECTS_MODE;

typedef struct {
    MUSIC_MODE music;
    EFFECTS_MODE effects;
} AUDIO;

extern const AUDIO *const g_Audio;

// Loads immutable sound resources from op/ and main/ and installs one
// resident driver. Keeps the physical board independent of arrangements.
// Bootstraps with op/miko EFC before the first process reload.
// Live output requires initialized core audio. Failure releases resources.
RESULT Audio_InitDriver(
    VFS *files, PMD_BOARD board, bool clock8, bool live_output);
void Audio_ShutdownDriver(void);

// Requires OPENING as the first process. Creates process-local controls and a
// fresh beeper. Loads miko effects for every process. Retains the resident
// driver, loaded song and application clock across process changes.
RESULT Audio_BeginProcess(PROGRAM_KIND program, const SETTINGS *settings);
void Audio_EndProcess(void);

// Changes effective modes without reloading resources or clearing requests.
RESULT Audio_Configure(const SETTINGS *settings);

// Services absolute elapsed application nanoseconds before commands and
// queries. Accepts repeated times; rejects decreasing times. Advances the
// resident driver even between processes and without live output.
// Completes the requested time even when presentation reports a failure.
RESULT Audio_Advance(uint64_t elapsed_nanoseconds);

// Returns the next resident timer deadline as absolute application
// nanoseconds, rounded up. Returns UINT64_MAX without a representable
// deadline. Does not advance time; remains available between processes.
uint64_t Audio_GetNextServiceTime(void);

// Resolves a script's song name, ignoring case.
RESULT Audio_FindSong(const char *name, MUSIC_ID *out);

// Stops before loading the current namespace's M or M2 arrangement; a
// song without an M2 file plays its M file. Disabled music skips loading
// and driver commands; a missing song is logged and stays silent.
void Audio_LoadSong(MUSIC_ID song);

// Loads the music room's song by its file base in MUSIC.DAT, as
// Audio_LoadSong does.
void Audio_LoadMusicRoomSong(const char *name);
void Audio_StartSong(void);
void Audio_StopSong(void);

// Fades out at a positive PMD speed and in at a negative one.
void Audio_FadeSong(int8_t speed);

#define AUDIO_NOTE_PARTS 7

// Supplies the notes that FM parts 1 to 5, then SSG parts 1 and 2, play,
// as the music room's keyboard reads them: 0xff for a part at rest or
// within its last gate ticks (at most four), and for all with music off.
void Audio_GetPartNotes(uint8_t out[AUDIO_NOTE_PARTS]);

// Reports whether music and effects are enabled.
bool Audio_IsMusicOn(void);
bool Audio_AreEffectsOn(void);

// Returns the resident measure at the last serviced time. Requires music
// enabled; scenes must use their non-musical timing when music is off.
uint16_t Audio_GetSongMeasure(void);

// Clears the priority hold without stopping the sounding voice.
void Audio_ResetEffects(void);

// Queues supported IDs 0..16 when effects are enabled; NONE does nothing.
// Equal priority restarts the hold. Update issues the request and advances
// its BYTE frame.
void Audio_PlayEffect(AUDIO_EFFECT id);
void Audio_UpdateEffects(void);

// Resets priority and starts playback immediately.
void Audio_ForceEffect(AUDIO_EFFECT id);
