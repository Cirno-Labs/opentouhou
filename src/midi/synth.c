#include "midi/synth.h"

#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/vfs/mount.h"
#include "midi/sc88/board.h"
#include "midi/sf2/bank.h"
#include "midi/sf2/synth.h"
#include "midi/system.h"

#include <string.h>

// Is where GeneralUser GS is installed in the game's files.
#define M_INSTALLED_SOUNDFONT "midi/GeneralUser-GS.sf2"

// Is the rate that MidiSynth_Render writes.
#define M_SAMPLE_RATE 48000

// Plays on one kind of synth. open sets the synth's device, and each
// other function takes that device.
typedef struct {
    RESULT (*open)(
        MIDI_SYNTH *synth, const MIDI_SETTINGS *settings, VFS *files);
    void (*send)(void *device, const uint8_t *data, uint32_t size);
    void (*render)(void *device, float *out, size_t frames);
    void (*reset)(void *device);
    void (*destroy)(void *device);
} M_BACKEND;

struct MIDI_SYNTH {
    const ALLOCATOR *allocator;
    // Is nullptr until the device opens.
    const M_BACKEND *backend;
    void *device;
    // Holds the SoundFont that the SoundFont synth plays, or nullptr.
    MIDI_SF2_BANK *bank;
};

static const char *const m_Kinds[] = {
    "soundfont", "sc88", "sc88pro", "system", nullptr,
};

static const CONFIG_OPTION m_Options[] = {
    CONFIG_ENUM(MIDI_SETTINGS, "midi", "synth", synth, 0, m_Kinds),
    CONFIG_STRING(MIDI_SETTINGS, "midi", "soundfont", soundfont, ""),
    CONFIG_STRING(MIDI_SETTINGS, "midi", "roms", roms, ""),
    CONFIG_STRING(MIDI_SETTINGS, "midi", "port", port, ""),
};

static const CONFIG_SCHEMA m_Schema =
    CONFIG_SCHEMA_OF(MIDI_SETTINGS, m_Options);

void MidiSynth_LoadSettings(const INI *const ini, MIDI_SETTINGS *const out)
{
    Config_Load(&m_Schema, ini, out);
}

// Sends sustain off and all notes off on every channel, for a synth
// without a reset of its own.
static void M_ResetNotes(
    void *const device,
    void (*const send)(void *device, const uint8_t *data, uint32_t size))
{
    for (uint8_t channel = 0; channel < 16; channel++) {
        const uint8_t sustain_off[] = { 0xb0 | channel, 64, 0 };
        const uint8_t notes_off[] = { 0xb0 | channel, 123, 0 };
        send(device, sustain_off, sizeof(sustain_off));
        send(device, notes_off, sizeof(notes_off));
    }
}

static void M_Sf2Send(
    void *const device, const uint8_t *const data, const uint32_t size)
{
    MidiSf2Synth_Send(device, data, size);
}

static void M_Sf2Render(
    void *const device, float *const out, const size_t frames)
{
    MidiSf2Synth_Render(device, out, frames);
}

static void M_Sf2Reset(void *const device)
{
    MidiSf2Synth_Reset(device);
}

static void M_Sf2Destroy(void *const device)
{
    MidiSf2Synth_Destroy(device);
}

static void M_Sc88Send(
    void *const device, const uint8_t *const data, const uint32_t size)
{
    MidiSc88_Send(device, data, size);
}

static void M_Sc88Render(
    void *const device, float *const out, const size_t frames)
{
    MidiSc88_Render(device, out, frames);
}

static void M_Sc88Reset(void *const device)
{
    M_ResetNotes(device, M_Sc88Send);
}

static void M_Sc88Destroy(void *const device)
{
    MidiSc88_Destroy(device);
}

static void M_SystemSend(
    void *const device, const uint8_t *const data, const uint32_t size)
{
    MidiSystem_Send(device, data, size);
}

// Keeps the device's clock with the caller's and writes silence, as the
// device plays the notes itself.
static void M_SystemRender(
    void *const device, float *const out, const size_t frames)
{
    MidiSystem_Advance(device, frames);
    memset(out, 0, frames * 2 * sizeof(*out));
}

static void M_SystemReset(void *const device)
{
    M_ResetNotes(device, M_SystemSend);
}

static void M_SystemDestroy(void *const device)
{
    MidiSystem_Close(device);
}

// Opens the SoundFont at path on the host, or the installed one in files
// when path is empty.
static RESULT M_OpenSoundFont(
    const char *const path, VFS *const files, READER *const out)
{
    if (path[0] == '\0') {
        return Vfs_Open(files, M_INSTALLED_SOUNDFONT, VFS_STREAM, out);
    }
    return Reader_OpenFile(out, path);
}

static RESULT M_LoadBank(
    const char *const path, VFS *const files, const ALLOCATOR *const allocator,
    MIDI_SF2_BANK **const out)
{
    READER reader;
    MUST(M_OpenSoundFont(path, files, &reader));
    const size_t size = Reader_Size(&reader);
    uint8_t *const data = Reader_ReadAlloc(&reader, size, allocator);
    RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    if (data != nullptr) {
        result = MidiSf2Bank_Load(data, size, allocator, out);
        Allocator_Free(allocator, data, size);
    }
    return result;
}

static RESULT M_OpenSoundFontSynth(
    MIDI_SYNTH *const synth, const MIDI_SETTINGS *const settings,
    VFS *const files)
{
    const ALLOCATOR *const allocator = synth->allocator;
    MUST(M_LoadBank(settings->soundfont, files, allocator, &synth->bank));
    MIDI_SF2_SYNTH *soundfont;
    MUST(
        MidiSf2Synth_Create(synth->bank, M_SAMPLE_RATE, allocator, &soundfont));
    synth->device = soundfont;
    return OK;
}

// Opens an emulated SC-88 of model from the ROMs in the host folder roms.
static RESULT M_OpenSc88(
    MIDI_SYNTH *const synth, const MIDI_SC88_MODEL model,
    const char *const roms)
{
    FAIL_IF(roms[0] == '\0', "No roms folder is set in [midi]");
    VFS *const vfs = Vfs_Create(synth->allocator);
    MIDI_SC88 *sc88 = nullptr;
    RESULT result = Vfs_MountDir(vfs, "", roms, 0, false);
    if (IS_OK(result)) {
        result = MidiSc88_Create(model, vfs, "", synth->allocator, &sc88);
    }
    Vfs_Destroy(vfs);
    synth->device = sc88;
    return result;
}

static RESULT M_OpenSc88Synth(
    MIDI_SYNTH *const synth, const MIDI_SETTINGS *const settings,
    VFS *const files)
{
    return M_OpenSc88(synth, MIDI_SC88_MODEL_SC88, settings->roms);
}

static RESULT M_OpenSc88ProSynth(
    MIDI_SYNTH *const synth, const MIDI_SETTINGS *const settings,
    VFS *const files)
{
    return M_OpenSc88(synth, MIDI_SC88_MODEL_SC88PRO, settings->roms);
}

static RESULT M_OpenSystem(
    MIDI_SYNTH *const synth, const MIDI_SETTINGS *const settings,
    VFS *const files)
{
    MIDI_SYSTEM *system;
    MUST(MidiSystem_Open(settings->port, synth->allocator, &system));
    synth->device = system;
    return OK;
}

static const M_BACKEND m_Backends[] = {
    [MIDI_SYNTH_SOUNDFONT] = {
        M_OpenSoundFontSynth,
        M_Sf2Send,
        M_Sf2Render,
        M_Sf2Reset,
        M_Sf2Destroy,
    },
    [MIDI_SYNTH_SC88] = {
        M_OpenSc88Synth,
        M_Sc88Send,
        M_Sc88Render,
        M_Sc88Reset,
        M_Sc88Destroy,
    },
    [MIDI_SYNTH_SC88PRO] = {
        M_OpenSc88ProSynth,
        M_Sc88Send,
        M_Sc88Render,
        M_Sc88Reset,
        M_Sc88Destroy,
    },
    [MIDI_SYNTH_SYSTEM] = {
        M_OpenSystem,
        M_SystemSend,
        M_SystemRender,
        M_SystemReset,
        M_SystemDestroy,
    },
};

RESULT MidiSynth_Create(
    const MIDI_SETTINGS *const settings, VFS *const files,
    const ALLOCATOR *const allocator, MIDI_SYNTH **const out)
{
    *out = nullptr;
    MIDI_SYNTH *const synth = Allocator_AllocZ(allocator, sizeof(*synth));
    FAIL_IF(synth == nullptr, "Out of memory for the MIDI synth");
    synth->allocator = allocator;
    const M_BACKEND *const backend = &m_Backends[settings->synth];
    const RESULT result = backend->open(synth, settings, files);
    if (synth->device != nullptr) {
        synth->backend = backend;
    }
    if (!IS_OK(result)) {
        MidiSynth_Destroy(synth);
        return result;
    }
    *out = synth;
    return OK;
}

void MidiSynth_Send(
    MIDI_SYNTH *const synth, const uint8_t *const data, const uint32_t size)
{
    synth->backend->send(synth->device, data, size);
}

void MidiSynth_Render(
    MIDI_SYNTH *const synth, float *const out, const size_t frames)
{
    synth->backend->render(synth->device, out, frames);
}

void MidiSynth_Reset(MIDI_SYNTH *const synth)
{
    synth->backend->reset(synth->device);
}

void MidiSynth_Destroy(MIDI_SYNTH *const synth)
{
    if (synth == nullptr) {
        return;
    }
    if (synth->backend != nullptr) {
        synth->backend->destroy(synth->device);
    }
    MidiSf2Bank_Free(synth->bank);
    Allocator_Free(synth->allocator, synth, sizeof(*synth));
}
