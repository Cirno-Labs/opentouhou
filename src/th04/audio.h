#pragma once

#include "th04/session.h"

#include "core/vfs.h"
#include "pc98/pmd.h"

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
// fresh beeper. Loads miko effects for OP and MAIN; MAINE keeps its beeper
// empty. Retains the resident driver, loaded song and application clock across
// process changes.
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

// Stops before loading the current namespace's M26 or M86 arrangement.
// Disabled music skips loading and driver commands. Names are 8.3 bases.
RESULT Audio_LoadSong(const char *base);
void Audio_StartSong(void);
void Audio_StopSong(void);
void Audio_FadeSong(int8_t speed);

// Returns the resident measure at the last serviced time. Requires music
// enabled; scenes must use their non-musical timing when music is off.
uint16_t Audio_GetSongMeasure(void);

// Clears the priority hold without stopping the sounding voice.
void Audio_ResetEffects(void);

// Queues supported IDs 0..16 when effects are enabled. Equal priority
// restarts the hold. Update issues the request and advances its BYTE frame.
void Audio_PlayEffect(int16_t id);
void Audio_UpdateEffects(void);

// Resets priority and starts playback immediately.
void Audio_ForceEffect(int16_t id);
