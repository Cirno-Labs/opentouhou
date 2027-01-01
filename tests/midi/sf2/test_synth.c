#include "tests/midi/sf2/builder.h"
#include "tests/test.h"
#include "tests/test_allocator.h"

#include "midi/sf2/synth.h"

#include <math.h>

#define M_RATE 48000
#define M_RANGE(low_, high_) ((uint16_t)((low_) | (high_) << 8))

// Is the left output of sample A at full volume, centred: 0.5 through
// equal-power pan and the synth's mix gain of 0.25.
#define M_LEVEL_A 0.0884f
#define M_LEVEL_B (M_LEVEL_A * 0.5f)

static int16_t m_Data[512];

static const MIDI_SF2_SAMPLE m_Samples[] = {
    {
        .start = 0,
        .end = 256,
        .loop_start = 16,
        .loop_end = 240,
        .sample_rate = M_RATE,
        .original_key = 60,
    },
    {
        .start = 256,
        .end = 512,
        .loop_start = 272,
        .loop_end = 496,
        .sample_rate = M_RATE,
        .original_key = 60,
    },
};

static const TEST_SF2_GENERATOR m_Melodic[] = {
    { MIDI_SF2_GEN_SAMPLE_MODES, 1 },
    { MIDI_SF2_GEN_RELEASE_VOL_ENV, (uint16_t)-3986 },
    { MIDI_SF2_GEN_SAMPLE_ID, 0 },
};

static const TEST_SF2_GENERATOR m_Hat[] = {
    { MIDI_SF2_GEN_KEY_RANGE, M_RANGE(42, 42) },
    { MIDI_SF2_GEN_SAMPLE_MODES, 1 },
    { MIDI_SF2_GEN_EXCLUSIVE_CLASS, 1 },
    { MIDI_SF2_GEN_SAMPLE_ID, 0 },
};

static const TEST_SF2_GENERATOR m_OpenHat[] = {
    { MIDI_SF2_GEN_KEY_RANGE, M_RANGE(46, 46) },
    { MIDI_SF2_GEN_SAMPLE_MODES, 1 },
    { MIDI_SF2_GEN_EXCLUSIVE_CLASS, 1 },
    { MIDI_SF2_GEN_SAMPLE_ID, 1 },
};

static const TEST_SF2_ZONE m_MelodicZones[] = {
    { m_Melodic, 3, nullptr, 0 },
};

static const TEST_SF2_ZONE m_DrumZones[] = {
    { m_Hat, 4, nullptr, 0 },
    { m_OpenHat, 4, nullptr, 0 },
};

static const TEST_SF2_INSTRUMENT m_Instruments[] = {
    { m_MelodicZones, 1 },
    { m_DrumZones, 2 },
};

static const TEST_SF2_GENERATOR m_PianoZone[] = {
    { MIDI_SF2_GEN_INSTRUMENT, 0 },
};

static const TEST_SF2_GENERATOR m_KitZone[] = {
    { MIDI_SF2_GEN_INSTRUMENT, 1 },
};

static const TEST_SF2_ZONE m_PianoZones[] = {
    { m_PianoZone, 1, nullptr, 0 },
};

static const TEST_SF2_ZONE m_KitZones[] = {
    { m_KitZone, 1, nullptr, 0 },
};

static const TEST_SF2_PRESET m_Presets[] = {
    { 0, 0, m_PianoZones, 1 },
    { 128, 0, m_KitZones, 1 },
};

static const TEST_SF2 m_Sf2 = {
    m_Presets, 2, m_Instruments, 2, m_Samples, 2, m_Data, 512,
};

static MIDI_SF2_BANK *M_LoadBank(void)
{
    for (size_t i = 0; i < 512; i++) {
        m_Data[i] = i < 256 ? 16384 : 8192;
    }
    return TestSf2_Load(&m_Sf2);
}

static void M_Send3(
    MIDI_SF2_SYNTH *const synth, const uint8_t status, const uint8_t first,
    const uint8_t second)
{
    const uint8_t message[] = { status, first, second };
    MidiSf2Synth_Send(synth, message, 3);
}

// Sets a channel to full volume with no reverb, so that it plays dry.
static void M_SetDry(MIDI_SF2_SYNTH *const synth, const uint8_t channel)
{
    M_Send3(synth, 0xb0 | channel, 7, 127);
    M_Send3(synth, 0xb0 | channel, 91, 0);
}

// Renders frames and returns the last left sample.
static float M_Level(MIDI_SF2_SYNTH *const synth, const size_t frames)
{
    static float out[M_RATE * 2];
    MidiSf2Synth_Render(synth, out, frames);
    return out[(frames - 1) * 2];
}

static bool M_IsNear(const float value, const float expected)
{
    return fabsf(value - expected) <= 0.02f * expected;
}

static MIDI_SF2_SYNTH *M_Create(const MIDI_SF2_BANK *const bank)
{
    MIDI_SF2_SYNTH *synth = nullptr;
    CHECK(Result_Log(
        MidiSf2Synth_Create(bank, M_RATE, &g_HeapAllocator, &synth),
        LOG_LEVEL_ERROR));
    return synth;
}

TEST(plays_and_releases_notes)
{
    MIDI_SF2_BANK *const bank = M_LoadBank();
    MIDI_SF2_SYNTH *const synth = M_Create(bank);
    M_SetDry(synth, 0);
    M_Send3(synth, 0x90, 60, 127);
    CHECK(M_IsNear(M_Level(synth, 4096), M_LEVEL_A));
    M_Send3(synth, 0x80, 60, 0);
    CHECK(fabsf(M_Level(synth, 9600)) < 1e-6f);

    // A note-on at velocity 0 is a note-off.
    M_Send3(synth, 0x90, 60, 127);
    M_Level(synth, 256);
    M_Send3(synth, 0x90, 60, 0);
    CHECK(fabsf(M_Level(synth, 9600)) < 1e-6f);

    // A note plays for 10 ms, however soon its note-off comes.
    M_Send3(synth, 0x90, 60, 127);
    M_Send3(synth, 0x80, 60, 0);
    CHECK(M_IsNear(M_Level(synth, M_RATE / 200), M_LEVEL_A));
    CHECK(fabsf(M_Level(synth, 9600)) < 1e-6f);
    MidiSf2Synth_Destroy(synth);
    MidiSf2Bank_Free(bank);
}

TEST(holds_notes_with_the_pedals)
{
    MIDI_SF2_BANK *const bank = M_LoadBank();
    MIDI_SF2_SYNTH *const synth = M_Create(bank);
    M_SetDry(synth, 0);
    M_Send3(synth, 0xb0, 64, 127);
    M_Send3(synth, 0x90, 60, 127);
    M_Send3(synth, 0x80, 60, 0);
    CHECK(M_IsNear(M_Level(synth, 14400), M_LEVEL_A));
    M_Send3(synth, 0xb0, 64, 0);
    CHECK(fabsf(M_Level(synth, 9600)) < 1e-6f);

    // Sostenuto holds the keys down when it is pressed, not later ones.
    M_Send3(synth, 0x90, 60, 127);
    M_Send3(synth, 0xb0, 66, 127);
    M_Send3(synth, 0x80, 60, 0);
    M_Send3(synth, 0x90, 62, 127);
    M_Send3(synth, 0x80, 62, 0);
    CHECK(M_IsNear(M_Level(synth, 9600), M_LEVEL_A));
    M_Send3(synth, 0xb0, 66, 0);
    CHECK(fabsf(M_Level(synth, 9600)) < 1e-6f);
    MidiSf2Synth_Destroy(synth);
    MidiSf2Bank_Free(bank);
}

TEST(cuts_notes_of_the_same_exclusive_class)
{
    MIDI_SF2_BANK *const bank = M_LoadBank();
    MIDI_SF2_SYNTH *const synth = M_Create(bank);
    M_SetDry(synth, 9);
    M_Send3(synth, 0x99, 42, 127);
    CHECK(M_IsNear(M_Level(synth, 1024), M_LEVEL_A));
    M_Send3(synth, 0x99, 46, 127);
    CHECK(M_IsNear(M_Level(synth, 2400), M_LEVEL_B));
    MidiSf2Synth_Destroy(synth);
    MidiSf2Bank_Free(bank);
}

TEST(follows_gs_part_messages)
{
    MIDI_SF2_BANK *const bank = M_LoadBank();
    MIDI_SF2_SYNTH *const synth = M_Create(bank);
    M_SetDry(synth, 0);
    // Makes part 1, on channel 0, a rhythm part.
    const uint8_t rhythm[] = {
        0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x11, 0x15, 0x01, 0x19, 0xf7,
    };
    MidiSf2Synth_Send(synth, rhythm, sizeof(rhythm));
    M_Send3(synth, 0x90, 46, 127);
    CHECK(M_IsNear(M_Level(synth, 1024), M_LEVEL_B));

    // Turns the part level down to 0.
    const uint8_t level[] = {
        0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x11, 0x19, 0x00, 0x16, 0xf7,
    };
    MidiSf2Synth_Send(synth, level, sizeof(level));
    CHECK(fabsf(M_Level(synth, 1024)) < 1e-4f);
    MidiSf2Synth_Destroy(synth);
    MidiSf2Bank_Free(bank);
}

TEST(falls_back_to_the_base_bank)
{
    MIDI_SF2_BANK *const bank = M_LoadBank();
    MIDI_SF2_SYNTH *const synth = M_Create(bank);
    M_SetDry(synth, 0);
    M_Send3(synth, 0xb0, 0, 8);
    const uint8_t program_0[] = { 0xc0, 0 };
    MidiSf2Synth_Send(synth, program_0, 2);
    M_Send3(synth, 0x90, 60, 127);
    CHECK(M_IsNear(M_Level(synth, 1024), M_LEVEL_A));
    M_Send3(synth, 0xb0, 120, 0);

    // A melodic program missing from the bank plays nothing.
    const uint8_t program_5[] = { 0xc0, 5 };
    MidiSf2Synth_Send(synth, program_5, 2);
    M_Send3(synth, 0x90, 60, 127);
    CHECK(fabsf(M_Level(synth, 1024)) < 1e-6f);

    // A missing drum kit plays kit 0.
    M_SetDry(synth, 9);
    const uint8_t kit_5[] = { 0xc9, 5 };
    MidiSf2Synth_Send(synth, kit_5, 2);
    M_Send3(synth, 0x99, 42, 127);
    CHECK(M_IsNear(M_Level(synth, 1024), M_LEVEL_A));
    MidiSf2Synth_Destroy(synth);
    MidiSf2Bank_Free(bank);
}

TEST(resets_on_sysex)
{
    MIDI_SF2_BANK *const bank = M_LoadBank();
    MIDI_SF2_SYNTH *const synth = M_Create(bank);
    M_SetDry(synth, 0);
    const uint8_t master_off[] = { 0xf0, 0x7f, 0x7f, 0x04, 0x01, 0, 0, 0xf7 };
    MidiSf2Synth_Send(synth, master_off, sizeof(master_off));
    M_Send3(synth, 0x90, 60, 127);
    CHECK(M_Level(synth, 1024) == 0.0f);

    // The GS reset restores the master volume and a volume of 100.
    const uint8_t gs_reset[] = {
        0xf0, 0x41, 0x10, 0x42, 0x12, 0x40, 0x00, 0x7f, 0x00, 0x41, 0xf7,
    };
    MidiSf2Synth_Send(synth, gs_reset, sizeof(gs_reset));
    M_Send3(synth, 0xb0, 91, 0);
    M_Send3(synth, 0x90, 60, 127);
    // Volume 100 attenuates by 41.5 cB through the concave curve.
    CHECK(M_IsNear(M_Level(synth, 1024), M_LEVEL_A * 0.6198f));
    MidiSf2Synth_Destroy(synth);
    MidiSf2Bank_Free(bank);
}

TEST(steals_voices_when_all_are_busy)
{
    MIDI_SF2_BANK *const bank = M_LoadBank();
    MIDI_SF2_SYNTH *const synth = M_Create(bank);
    for (uint8_t channel = 0; channel < 3; channel++) {
        M_SetDry(synth, channel);
    }
    for (int i = 0; i < 300; i++) {
        M_Send3(synth, (uint8_t)(0x90 | i / 128), (uint8_t)(i % 128), 100);
    }
    const float level = M_Level(synth, 1024);
    CHECK(isfinite(level));
    CHECK(level > 0.0f);
    MidiSf2Synth_Reset(synth);
    M_Level(synth, 9600);
    CHECK(fabsf(M_Level(synth, 1024)) < 1e-4f);
    MidiSf2Synth_Destroy(synth);
    MidiSf2Bank_Free(bank);
}

TEST(frees_what_it_allocates)
{
    MIDI_SF2_BANK *const bank = M_LoadBank();
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SF2_SYNTH *synth = nullptr;
    CHECK(Result_Log(
        MidiSf2Synth_Create(bank, M_RATE, &allocator.allocator, &synth),
        LOG_LEVEL_ERROR));
    MidiSf2Synth_Destroy(synth);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    MidiSf2Bank_Free(bank);
}
