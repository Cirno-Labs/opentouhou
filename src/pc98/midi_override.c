#include "pc98/midi_override.h"

#include "midi/smf.h"

// PMD steps its fade every eight Timer A ticks until the level passes 255.
// Timer A runs at 0, 1024 * 72 cycles of the 7.9872 MHz OPNA clock.
#define M_PMD_FADE_LEVELS 256
#define M_PMD_FADE_STEP_SECONDS (8.0f * 1024.0f * 72.0f / 7987200.0f)

RESULT MidiOverride_LoadSong(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    MIDI_SONG **const out)
{
    *out = nullptr;
    char path[MIDI_SESSION_PATH_SIZE];
    if (!MidiSession_FindMod(files, name, path)) {
        return OK;
    }
    const MIDI_SMF_OPTIONS options = MidiSession_GetLoopOptions();
    return MidiSmf_Read(files, path, &options, allocator, out);
}

MIDI_SESSION *MidiOverride_Create(
    const MIDI_SETTINGS *const settings, VFS *const files,
    const ALLOCATOR *const allocator)
{
    const MIDI_SMF_OPTIONS options = MidiSession_GetLoopOptions();
    return MidiSession_Create(
        settings, files, &options, "MIDI songs play on FM", allocator);
}

RESULT MidiOverride_Load(MIDI_SESSION *const session, const char *const name)
{
    MidiSession_SetSong(session, nullptr);
    char path[MIDI_SESSION_PATH_SIZE];
    if (!MidiSession_FindMod(MidiSession_GetFiles(session), name, path)) {
        return OK;
    }
    MUST(MidiSession_Load(session, path));
    // A synth that fails to open drops the song, and the game plays FM.
    Result_Ignore(MidiSession_Open(session));
    return OK;
}

void MidiOverride_FadePmd(MIDI_SESSION *const session, const int8_t speed)
{
    if (speed <= 0) {
        return;
    }
    const int steps = (M_PMD_FADE_LEVELS + speed - 1) / speed;
    MidiSession_FadeOut(session, (float)steps * M_PMD_FADE_STEP_SECONDS);
}

uint16_t MidiOverride_GetMeasure(const MIDI_SESSION *const session)
{
    const MIDI_SONG *const song = MidiSession_GetSong(session);
    if (song == nullptr) {
        return 0;
    }
    const uint64_t ticks = MidiSession_GetTicks(session);
    const uint64_t quarter = MidiSong_GetTicksPerQuarter(song);
    return (uint16_t)(ticks / (quarter * 4));
}
