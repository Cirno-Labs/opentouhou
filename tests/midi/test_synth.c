#include "tests/midi/sf2/builder.h"
#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"
#include "core/ini/parse.h"
#include "core/vfs/mount.h"
#include "midi/synth.h"

#include <math.h>
#include <string.h>

#define M_FRAMES 480

static int16_t m_Data[256];

static const MIDI_SF2_SAMPLE m_Samples[] = {
    {
        .start = 0,
        .end = 256,
        .loop_start = 16,
        .loop_end = 240,
        .sample_rate = 48000,
        .original_key = 60,
    },
};

static const TEST_SF2_GENERATOR m_Tone[] = {
    { MIDI_SF2_GEN_SAMPLE_MODES, 1 },
    { MIDI_SF2_GEN_SAMPLE_ID, 0 },
};

static const TEST_SF2_ZONE m_ToneZones[] = {
    { m_Tone, 2, nullptr, 0 },
};

static const TEST_SF2_INSTRUMENT m_Instruments[] = {
    { m_ToneZones, 1 },
};

static const TEST_SF2_GENERATOR m_PianoZone[] = {
    { MIDI_SF2_GEN_INSTRUMENT, 0 },
};

static const TEST_SF2_ZONE m_PianoZones[] = {
    { m_PianoZone, 1, nullptr, 0 },
};

static const TEST_SF2_PRESET m_Presets[] = {
    { 0, 0, m_PianoZones, 1 },
};

static const TEST_SF2 m_Sf2 = {
    m_Presets, 1, m_Instruments, 1, m_Samples, 1, m_Data, 256,
};

// Writes the test SoundFont to directory/name and returns its path.
// Mem_Free releases the path.
static char *M_WriteSoundFont(const char *const directory, const char *name)
{
    for (size_t i = 0; i < 256; i++) {
        m_Data[i] = 16384;
    }
    size_t size = 0;
    uint8_t *const data = TestSf2_Build(&m_Sf2, &size);
    char *const path = TestDir_Join(directory, name);
    TestDir_Write(path, data, size);
    TestSf2_Free(data, size);
    return path;
}

// Plays a note for M_FRAMES frames and returns the largest sample.
static float M_PlayNote(MIDI_SYNTH *const synth)
{
    static float out[M_FRAMES * 2];
    const uint8_t note_on[] = { 0x90, 60, 127 };
    MidiSynth_Send(synth, note_on, sizeof(note_on));
    MidiSynth_Render(synth, out, M_FRAMES);
    float peak = 0.0f;
    for (size_t i = 0; i < M_FRAMES * 2; i++) {
        peak = fmaxf(peak, fabsf(out[i]));
    }
    return peak;
}

static void M_LoadSettings(const char *const text, MIDI_SETTINGS *const out)
{
    INI *ini = nullptr;
    const RESULT parsed = Ini_Parse(text, strlen(text), &g_HeapAllocator, &ini);
    CHECK(Result_Log(parsed, LOG_LEVEL_ERROR));
    MidiSynth_LoadSettings(ini, out);
    Ini_Free(ini);
}

TEST(loads_settings)
{
    MIDI_SETTINGS settings;
    M_LoadSettings("", &settings);
    CHECK_EQ_INT(settings.synth, MIDI_SYNTH_SOUNDFONT);
    CHECK(settings.soundfont[0] == '\0');
    CHECK(settings.roms[0] == '\0');
    CHECK(settings.port[0] == '\0');

    M_LoadSettings(
        "[midi]\nsynth = system\nsoundfont = gs.sf2\nroms = roms\n"
        "port = Out\n",
        &settings);
    CHECK_EQ_INT(settings.synth, MIDI_SYNTH_SYSTEM);
    CHECK(strcmp(settings.soundfont, "gs.sf2") == 0);
    CHECK(strcmp(settings.roms, "roms") == 0);
    CHECK(strcmp(settings.port, "Out") == 0);

    M_LoadSettings("[midi]\nsynth = opl\n", &settings);
    CHECK_EQ_INT(settings.synth, MIDI_SYNTH_SOUNDFONT);
}

TEST(opens_the_installed_soundfont)
{
    char *const directory = TestDir_Prepare("opens_the_installed_soundfont");
    Mem_Free(M_WriteSoundFont(directory, "GeneralUser-GS.sf2"));
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    const RESULT mounted = Vfs_MountDir(files, "midi", directory, 0, false);
    CHECK(Result_Log(mounted, LOG_LEVEL_ERROR));
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SETTINGS settings;
    M_LoadSettings("", &settings);
    MIDI_SYNTH *synth = nullptr;
    const RESULT opened =
        MidiSynth_Create(&settings, files, &allocator.allocator, &synth);
    CHECK(Result_Log(opened, LOG_LEVEL_ERROR));
    if (synth != nullptr) {
        CHECK(M_PlayNote(synth) > 0.01f);
        MidiSynth_Reset(synth);
    }
    MidiSynth_Destroy(synth);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    Vfs_Destroy(files);
    Mem_Free(directory);
}

TEST(opens_a_soundfont_path)
{
    char *const directory = TestDir_Prepare("opens_a_soundfont_path");
    char *const path = M_WriteSoundFont(directory, "bank.sf2");
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SETTINGS settings;
    M_LoadSettings("", &settings);
    strcpy(settings.soundfont, path);
    MIDI_SYNTH *synth = nullptr;
    const RESULT opened =
        MidiSynth_Create(&settings, files, &allocator.allocator, &synth);
    CHECK(Result_Log(opened, LOG_LEVEL_ERROR));
    if (synth != nullptr) {
        CHECK(M_PlayNote(synth) > 0.01f);
    }
    MidiSynth_Destroy(synth);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    Vfs_Destroy(files);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(fails_without_its_files)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SETTINGS settings;
    M_LoadSettings("", &settings);
    MIDI_SYNTH *synth = nullptr;
    CHECK(!Result_Ignore(
        MidiSynth_Create(&settings, files, &allocator.allocator, &synth)));
    CHECK(synth == nullptr);

    M_LoadSettings("[midi]\nsynth = sc88pro\n", &settings);
    CHECK(!Result_Ignore(
        MidiSynth_Create(&settings, files, &allocator.allocator, &synth)));
    CHECK(synth == nullptr);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    Vfs_Destroy(files);
}
