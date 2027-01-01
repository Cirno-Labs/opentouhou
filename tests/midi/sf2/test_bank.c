#include "tests/midi/sf2/builder.h"
#include "tests/test.h"
#include "tests/test_allocator.h"

#include "midi/sf2/bank.h"

#define M_RANGE(low_, high_) ((uint16_t)((low_) | (high_) << 8))

static const int16_t m_Data[8] = { 0, 100, 200, 300, 400, 300, 200, 100 };

static const MIDI_SF2_SAMPLE m_Samples[] = {
    {
        .start = 0,
        .end = 8,
        .loop_start = 2,
        .loop_end = 6,
        .sample_rate = 24000,
        .original_key = 60,
        .correction = -5,
    },
};

static const MIDI_SF2_MODULATOR m_InstrumentModulators[] = {
    { 0x0081, MIDI_SF2_GEN_INITIAL_FILTER_FC, 300, 0, 0 },
    { 0x0587, MIDI_SF2_GEN_INITIAL_ATTENUATION, 480, 0, 0 },
};

static const MIDI_SF2_MODULATOR m_PresetModulators[] = {
    { 0x0587, MIDI_SF2_GEN_INITIAL_ATTENUATION, 20, 0, 0 },
};

static const TEST_SF2_GENERATOR m_InstrumentGlobal[] = {
    { MIDI_SF2_GEN_ATTACK_VOL_ENV, 1200 },
};

static const TEST_SF2_GENERATOR m_InstrumentLow[] = {
    { MIDI_SF2_GEN_KEY_RANGE, M_RANGE(0, 63) },
    { MIDI_SF2_GEN_SAMPLE_ID, 0 },
};

static const TEST_SF2_GENERATOR m_InstrumentHigh[] = {
    { MIDI_SF2_GEN_KEY_RANGE, M_RANGE(64, 127) },
    { MIDI_SF2_GEN_INITIAL_ATTENUATION, 100 },
    { MIDI_SF2_GEN_SAMPLE_ID, 0 },
};

static const TEST_SF2_ZONE m_InstrumentZones[] = {
    { m_InstrumentGlobal, 1, m_InstrumentModulators, 2 },
    { m_InstrumentLow, 2, nullptr, 0 },
    { m_InstrumentHigh, 3, nullptr, 0 },
};

static const TEST_SF2_GENERATOR m_PresetGlobal[] = {
    { MIDI_SF2_GEN_REVERB_EFFECTS_SEND, 100 },
};

static const TEST_SF2_GENERATOR m_PresetLocal[] = {
    { MIDI_SF2_GEN_KEY_RANGE, M_RANGE(50, 70) },
    { MIDI_SF2_GEN_VEL_RANGE, M_RANGE(10, 100) },
    { MIDI_SF2_GEN_FINE_TUNE, 10 },
    // A preset may not offset a sample's positions.
    { MIDI_SF2_GEN_START_ADDRS_OFFSET, 3 },
    { MIDI_SF2_GEN_INSTRUMENT, 0 },
};

static const TEST_SF2_ZONE m_PresetZones[] = {
    { m_PresetGlobal, 1, nullptr, 0 },
    { m_PresetLocal, 5, m_PresetModulators, 1 },
};

static const TEST_SF2_PRESET m_Presets[] = {
    { 0, 5, m_PresetZones, 2 },
};

static const TEST_SF2_INSTRUMENT m_Instruments[] = {
    { m_InstrumentZones, 3 },
};

static const TEST_SF2 m_Sf2 = {
    m_Presets, 1, m_Instruments, 1, m_Samples, 1, m_Data, 8,
};

static const MIDI_SF2_MODULATOR *M_FindModulator(
    const MIDI_SF2_REGION *const region, const uint16_t source,
    const uint16_t destination)
{
    for (uint32_t i = 0; i < region->modulator_count; i++) {
        const MIDI_SF2_MODULATOR *const modulator = &region->modulators[i];
        if (modulator->source == source
            && modulator->destination == destination) {
            return modulator;
        }
    }
    return nullptr;
}

TEST(resolves_a_preset_into_regions)
{
    MIDI_SF2_BANK *const bank = TestSf2_Load(&m_Sf2);
    const MIDI_SF2_PRESET *const preset = MidiSf2Bank_FindPreset(bank, 0, 5);
    CHECK(preset != nullptr);
    size_t count = 0;
    const MIDI_SF2_REGION *const regions =
        MidiSf2Bank_GetRegions(preset, &count);
    CHECK_EQ_INT(count, 2);

    const MIDI_SF2_REGION *const low = &regions[0];
    CHECK_EQ_INT(low->key_low, 50);
    CHECK_EQ_INT(low->key_high, 63);
    CHECK_EQ_INT(low->velocity_low, 10);
    CHECK_EQ_INT(low->velocity_high, 100);
    CHECK_EQ_INT(low->generators[MIDI_SF2_GEN_ATTACK_VOL_ENV], 1200);
    CHECK_EQ_INT(low->generators[MIDI_SF2_GEN_REVERB_EFFECTS_SEND], 100);
    CHECK_EQ_INT(low->generators[MIDI_SF2_GEN_FINE_TUNE], 10);
    CHECK_EQ_INT(low->generators[MIDI_SF2_GEN_START_ADDRS_OFFSET], 0);
    CHECK_EQ_INT(low->generators[MIDI_SF2_GEN_INITIAL_FILTER_FC], 13500);
    CHECK_EQ_INT(low->generators[MIDI_SF2_GEN_DECAY_VOL_ENV], -12000);
    CHECK_EQ_INT(low->generators[MIDI_SF2_GEN_SCALE_TUNING], 100);
    CHECK_EQ_INT(low->sample->sample_rate, 24000);
    CHECK_EQ_INT(low->sample->correction, -5);

    const MIDI_SF2_REGION *const high = &regions[1];
    CHECK_EQ_INT(high->key_low, 64);
    CHECK_EQ_INT(high->key_high, 70);
    CHECK_EQ_INT(high->generators[MIDI_SF2_GEN_INITIAL_ATTENUATION], 100);

    // The default modulators, one new, and CC7 replaced then offset.
    CHECK_EQ_INT(low->modulator_count, 11);
    const MIDI_SF2_MODULATOR *const volume =
        M_FindModulator(low, 0x0587, MIDI_SF2_GEN_INITIAL_ATTENUATION);
    CHECK(volume != nullptr);
    CHECK_EQ_INT(volume->amount, 500);
    const MIDI_SF2_MODULATOR *const wheel =
        M_FindModulator(low, 0x0081, MIDI_SF2_GEN_INITIAL_FILTER_FC);
    CHECK(wheel != nullptr);
    CHECK_EQ_INT(wheel->amount, 300);
    CHECK(
        M_FindModulator(low, 0x058b, MIDI_SF2_GEN_INITIAL_ATTENUATION)
        != nullptr);

    size_t samples = 0;
    const int16_t *const data = MidiSf2Bank_GetSampleData(bank, &samples);
    CHECK_EQ_INT(samples, 8);
    CHECK_EQ_INT(data[4], 400);
    MidiSf2Bank_Free(bank);
}

TEST(finds_presets_by_bank_and_program)
{
    MIDI_SF2_BANK *const bank = TestSf2_Load(&m_Sf2);
    CHECK(MidiSf2Bank_FindPreset(bank, 0, 5) != nullptr);
    CHECK(MidiSf2Bank_FindPreset(bank, 1, 5) == nullptr);
    CHECK(MidiSf2Bank_FindPreset(bank, 0, 6) == nullptr);
    MidiSf2Bank_Free(bank);
    MidiSf2Bank_Free(nullptr);
}

TEST(frees_everything_it_allocates)
{
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    size_t size = 0;
    uint8_t *const data = TestSf2_Build(&m_Sf2, &size);
    MIDI_SF2_BANK *bank = nullptr;
    CHECK(Result_Log(
        MidiSf2Bank_Load(data, size, &allocator.allocator, &bank),
        LOG_LEVEL_ERROR));
    MidiSf2Bank_Free(bank);
    CHECK_EQ_INT(allocator.live_blocks, 0);

    // A truncated file fails without leaking.
    CHECK(!Result_Ignore(
        MidiSf2Bank_Load(data, size - 10, &allocator.allocator, &bank)));
    CHECK(bank == nullptr);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    TestSf2_Free(data, size);
}

static bool M_Loads(const TEST_SF2 *const sf2)
{
    size_t size = 0;
    uint8_t *const data = TestSf2_Build(sf2, &size);
    MIDI_SF2_BANK *bank = nullptr;
    const bool loaded =
        Result_Ignore(MidiSf2Bank_Load(data, size, &g_HeapAllocator, &bank));
    MidiSf2Bank_Free(bank);
    TestSf2_Free(data, size);
    return loaded;
}

TEST(rejects_bad_indices)
{
    static const TEST_SF2_GENERATOR bad_sample[] = {
        { MIDI_SF2_GEN_SAMPLE_ID, 1 },
    };
    const TEST_SF2_ZONE sample_zone = { bad_sample, 1, nullptr, 0 };
    const TEST_SF2_INSTRUMENT sample_instrument = { &sample_zone, 1 };
    TEST_SF2 sf2 = m_Sf2;
    sf2.instruments = &sample_instrument;
    CHECK(!M_Loads(&sf2));

    static const TEST_SF2_GENERATOR bad_instrument[] = {
        { MIDI_SF2_GEN_INSTRUMENT, 1 },
    };
    const TEST_SF2_ZONE instrument_zone = { bad_instrument, 1, nullptr, 0 };
    const TEST_SF2_PRESET instrument_preset = { 0, 0, &instrument_zone, 1 };
    sf2 = m_Sf2;
    sf2.presets = &instrument_preset;
    CHECK(!M_Loads(&sf2));

    const MIDI_SF2_SAMPLE long_sample = { .end = 9, .sample_rate = 1 };
    sf2 = m_Sf2;
    sf2.samples = &long_sample;
    CHECK(!M_Loads(&sf2));

    const uint8_t not_sf2[] = "RIFF\4\0\0\0WAVE";
    MIDI_SF2_BANK *bank = nullptr;
    CHECK(!Result_Ignore(MidiSf2Bank_Load(
        not_sf2, sizeof(not_sf2) - 1, &g_HeapAllocator, &bank)));
}
