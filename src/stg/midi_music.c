#include "stg/midi_music.h"

#include "core/base/log.h"
#include "midi/smf.h"

#include <string.h>

#define M_NANOSECONDS_PER_TICK_NUMERATOR 50000000
#define M_NANOSECONDS_PER_TICK_DENOMINATOR 3

// Writes the .mid path of song path: a mod's midi/<name>.mid when it has
// one, else path with its extension swapped for .mid.
static RESULT M_GetMidPath(
    VFS *const files, const char *const path,
    char out[const MIDI_SESSION_PATH_SIZE])
{
    if (MidiSession_FindMod(files, path, out)) {
        return OK;
    }
    const char *const slash = strrchr(path, '/');
    const char *const name = slash != nullptr ? slash + 1 : path;
    const char *const dot = strrchr(name, '.');
    const size_t stem = dot != nullptr ? (size_t)(dot - path) : strlen(path);
    FAIL_IF(
        stem + 5 > MIDI_SESSION_PATH_SIZE, "music path %s is too long", path);
    memcpy(out, path, stem);
    strcpy(out + stem, ".mid");
    return OK;
}

MIDI_SESSION *MidiMusic_Create(
    const MIDI_SETTINGS *const settings, VFS *const files,
    const ALLOCATOR *const allocator)
{
    // The songs store their tempos in base 257.
    MIDI_SMF_OPTIONS options = MidiSession_GetLoopOptions();
    options.tempo_in_base_257 = true;
    return MidiSession_Create(
        settings, files, &options, "MIDI music plays from the wave files",
        allocator);
}

RESULT MidiMusic_Play(MIDI_SESSION *const session, const char *const path)
{
    MidiSession_SetSong(session, nullptr);
    MUST(MidiSession_Open(session));
    char mid_path[MIDI_SESSION_PATH_SIZE];
    RESULT result = M_GetMidPath(MidiSession_GetFiles(session), path, mid_path);
    if (IS_OK(result)) {
        result = MidiSession_Load(session, mid_path);
    }
    if (Result_Log(result, LOG_LEVEL_WARNING)) {
        MidiSession_Play(session);
    }
    return OK;
}

void MidiMusic_Advance(MIDI_SESSION *const session, const uint64_t ticks)
{
    const uint64_t nanoseconds = ticks * M_NANOSECONDS_PER_TICK_NUMERATOR
        / M_NANOSECONDS_PER_TICK_DENOMINATOR;
    MidiSession_Advance(session, nanoseconds);
}
