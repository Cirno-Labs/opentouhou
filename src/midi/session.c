#include "midi/session.h"

#include "core/base/log.h"
#include "midi/player.h"

#include <stdio.h>
#include <string.h>

struct MIDI_SESSION {
    const MIDI_SETTINGS *settings;
    VFS *files;
    MIDI_SMF_OPTIONS options;
    const char *fallback;
    const ALLOCATOR *allocator;
    MIDI_SYNTH *synth;
    MIDI_PLAYER *player;
    // Is the song for the next start, owned or borrowed.
    const MIDI_SONG *song;
    // Is the song that MidiSession_Load read, freed with the session.
    MIDI_SONG *owned;
    // Is the time of the last MidiSession_Advance.
    uint64_t elapsed;
    // Is the time at which the player was created.
    uint64_t origin;
    // Is set once the synth failed to open or to render.
    bool failed;
};

MIDI_SESSION *MidiSession_Create(
    const MIDI_SETTINGS *const settings, VFS *const files,
    const MIDI_SMF_OPTIONS *const options, const char *const fallback,
    const ALLOCATOR *const allocator)
{
    MIDI_SESSION *const session = Allocator_Alloc(allocator, sizeof(*session));
    *session = (MIDI_SESSION) {
        .settings = settings,
        .files = files,
        .options = options != nullptr ? *options : (MIDI_SMF_OPTIONS) {},
        .fallback = fallback,
        .allocator = allocator,
    };
    return session;
}

MIDI_SMF_OPTIONS MidiSession_GetLoopOptions(void)
{
    return (MIDI_SMF_OPTIONS) {
        .loop_start_controller = 2,
        .loop_end_controller = 4,
    };
}

bool MidiSession_FindMod(
    VFS *const files, const char *const path,
    char out[const MIDI_SESSION_PATH_SIZE])
{
    const char *const slash = strrchr(path, '/');
    const char *const name = slash != nullptr ? slash + 1 : path;
    const char *const dot = strrchr(name, '.');
    const int stem = dot != nullptr ? (int)(dot - name) : (int)strlen(name);
    const int length =
        snprintf(out, MIDI_SESSION_PATH_SIZE, "midi/%.*s.mid", stem, name);
    return length >= 0 && length < MIDI_SESSION_PATH_SIZE
        && Vfs_Exists(files, out);
}

static void M_Close(MIDI_SESSION *const session)
{
    MidiPlayer_Destroy(session->player);
    MidiSynth_Destroy(session->synth);
    session->player = nullptr;
    session->synth = nullptr;
}

static void M_DropSong(MIDI_SESSION *const session)
{
    if (session->player != nullptr) {
        MidiPlayer_SetSong(session->player, nullptr);
    }
    MidiSong_Free(session->owned);
    session->owned = nullptr;
    session->song = nullptr;
}

// Logs the failure once, behind the fallback, and leaves the synth closed
// without a song.
static void M_Fail(MIDI_SESSION *const session, const RESULT result)
{
    Result_Log(
        Result_Prefix(result, "%s", session->fallback), LOG_LEVEL_WARNING);
    M_DropSong(session);
    M_Close(session);
    session->failed = true;
}

RESULT MidiSession_Open(MIDI_SESSION *const session)
{
    if (session->player != nullptr) {
        return OK;
    }
    FAIL_IF(session->failed, "the MIDI synth failed");
    const AUDIO_GROUP group = AUDIO_GROUP_MUSIC;
    RESULT result = MidiSynth_Create(
        session->settings, session->files, session->allocator, &session->synth);
    if (IS_OK(result)) {
        result = MidiPlayer_Create(
            session->synth, &group, session->allocator, &session->player);
    }
    if (!IS_OK(result)) {
        M_Fail(session, result);
        return FAIL("the MIDI synth failed");
    }
    // The player's clock starts at the open, so time before it plays
    // nothing.
    session->origin = session->elapsed;
    MidiPlayer_SetSong(session->player, session->song);
    return OK;
}

RESULT MidiSession_Load(MIDI_SESSION *const session, const char *const path)
{
    M_DropSong(session);
    MUST(MidiSmf_Read(
        session->files, path, &session->options, session->allocator,
        &session->owned));
    MidiSession_SetSong(session, session->owned);
    return OK;
}

void MidiSession_SetSong(
    MIDI_SESSION *const session, const MIDI_SONG *const song)
{
    if (song != session->owned) {
        M_DropSong(session);
    }
    session->song = song;
    if (session->player != nullptr) {
        MidiPlayer_SetSong(session->player, song);
    }
}

void MidiSession_Play(MIDI_SESSION *const session)
{
    if (session->player != nullptr && session->song != nullptr) {
        MidiPlayer_Play(session->player);
    }
}

void MidiSession_Stop(MIDI_SESSION *const session)
{
    if (session->player != nullptr) {
        MidiPlayer_Stop(session->player);
    }
}

void MidiSession_FadeOut(MIDI_SESSION *const session, const float seconds)
{
    if (session->player == nullptr) {
        return;
    }
    const float nanoseconds = seconds > 0.0f ? seconds * 1e9f : 0.0f;
    MidiPlayer_FadeOut(session->player, (uint64_t)nanoseconds);
}

void MidiSession_Attenuate(MIDI_SESSION *const session, const uint8_t amount)
{
    if (session->player != nullptr) {
        MidiPlayer_Attenuate(session->player, amount);
    }
}

VFS *MidiSession_GetFiles(const MIDI_SESSION *const session)
{
    return session->files;
}

const MIDI_SONG *MidiSession_GetSong(const MIDI_SESSION *const session)
{
    return session->song;
}

uint64_t MidiSession_GetTicks(const MIDI_SESSION *const session)
{
    if (session->player == nullptr) {
        return 0;
    }
    return MidiPlayer_GetTicks(session->player);
}

float MidiSession_GetVolume(const MIDI_SESSION *const session)
{
    if (session->player == nullptr) {
        return 1.0f;
    }
    return MidiPlayer_GetVolume(session->player);
}

bool MidiSession_HasFailed(const MIDI_SESSION *const session)
{
    return session->failed;
}

void MidiSession_Advance(
    MIDI_SESSION *const session, const uint64_t elapsed_nanoseconds)
{
    session->elapsed = elapsed_nanoseconds;
    if (session->player == nullptr) {
        return;
    }
    const uint64_t time = elapsed_nanoseconds - session->origin;
    const RESULT result = MidiPlayer_Advance(session->player, time);
    if (!IS_OK(result)) {
        M_Fail(session, result);
    }
}

void MidiSession_Destroy(MIDI_SESSION *const session)
{
    if (session == nullptr) {
        return;
    }
    M_Close(session);
    MidiSong_Free(session->owned);
    Allocator_Free(session->allocator, session, sizeof(*session));
}
