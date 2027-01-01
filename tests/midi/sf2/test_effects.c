#include "tests/test.h"
#include "tests/test_allocator.h"

#include "midi/sf2/effects.h"

#include <math.h>
#include <string.h>

#define M_RATE 48000
#define M_FRAMES (M_RATE * 2)

static float m_Reverb[M_FRAMES];
static float m_Chorus[M_FRAMES];
static float m_Out[M_FRAMES * 2];

// Processes M_FRAMES frames with an impulse on one send.
static void M_Impulse(MIDI_SF2_EFFECTS *const effects, const bool reverb)
{
    memset(m_Reverb, 0, sizeof(m_Reverb));
    memset(m_Chorus, 0, sizeof(m_Chorus));
    memset(m_Out, 0, sizeof(m_Out));
    if (reverb) {
        m_Reverb[0] = 1.0f;
    } else {
        m_Chorus[0] = 1.0f;
    }
    MidiSf2Effects_Process(effects, m_Reverb, m_Chorus, m_Out, M_FRAMES);
}

// Returns the energy of one side of the output between two times, in
// seconds.
static float M_Energy(const int side, const float from, const float to)
{
    float energy = 0.0f;
    for (size_t i = (size_t)(from * M_RATE); i < (size_t)(to * M_RATE); i++) {
        energy += m_Out[i * 2 + side] * m_Out[i * 2 + side];
    }
    return energy;
}

static MIDI_SF2_EFFECTS *M_Create(
    const uint32_t sample_rate, const ALLOCATOR *const allocator)
{
    MIDI_SF2_EFFECTS *effects = nullptr;
    CHECK(Result_Log(
        MidiSf2Effects_Create(sample_rate, allocator, &effects),
        LOG_LEVEL_ERROR));
    return effects;
}

TEST(rings_out_a_stereo_reverb)
{
    MIDI_SF2_EFFECTS *const effects = M_Create(M_RATE, &g_HeapAllocator);
    M_Impulse(effects, true);
    const float early = M_Energy(0, 0.0f, 0.5f);
    const float late = M_Energy(0, 1.5f, 2.0f);
    CHECK(early > 0.0f);
    CHECK(late > 0.0f);
    CHECK(late < early * 0.1f);
    CHECK(m_Out[3000 * 2] != m_Out[3000 * 2 + 1]);

    // A smaller room dies away sooner.
    MidiSf2Effects_Reset(effects);
    MidiSf2Effects_SetReverbType(effects, MIDI_SF2_REVERB_ROOM_1);
    M_Impulse(effects, true);
    CHECK(M_Energy(0, 1.5f, 2.0f) < late);

    // The reset silences the tail.
    MidiSf2Effects_Reset(effects);
    memset(m_Reverb, 0, sizeof(m_Reverb));
    memset(m_Out, 0, sizeof(m_Out));
    MidiSf2Effects_Process(effects, m_Reverb, m_Chorus, m_Out, M_FRAMES);
    CHECK(M_Energy(0, 0.0f, 2.0f) == 0.0f);
    MidiSf2Effects_Destroy(effects);
}

TEST(echoes_for_the_delay_types)
{
    MIDI_SF2_EFFECTS *const effects = M_Create(M_RATE, &g_HeapAllocator);
    MidiSf2Effects_SetReverbType(effects, MIDI_SF2_REVERB_DELAY);
    M_Impulse(effects, true);
    CHECK(fabsf(m_Out[12001 * 2] - 0.25f) < 1e-6f);
    CHECK(fabsf(m_Out[12001 * 2 + 1] - 0.25f) < 1e-6f);
    CHECK(M_Energy(0, 0.0f, 0.25f) == 0.0f);

    // Bounces the echo from the left to the right.
    MidiSf2Effects_Reset(effects);
    MidiSf2Effects_SetReverbType(effects, MIDI_SF2_REVERB_PANNING_DELAY);
    M_Impulse(effects, true);
    CHECK(fabsf(m_Out[12001 * 2] - 0.25f) < 1e-6f);
    CHECK(m_Out[12001 * 2 + 1] == 0.0f);
    CHECK(fabsf(m_Out[24002 * 2 + 1] - 0.25f * 0.45f) < 1e-6f);
    MidiSf2Effects_Destroy(effects);
}

TEST(delays_the_chorus_send)
{
    MIDI_SF2_EFFECTS *const effects = M_Create(M_RATE, &g_HeapAllocator);
    MidiSf2Effects_SetChorusType(effects, MIDI_SF2_CHORUS_SHORT_DELAY);
    M_Impulse(effects, false);
    CHECK(fabsf(m_Out[961 * 2] - 1.0f) < 1e-3f);
    CHECK(fabsf(m_Out[961 * 2 + 1] - 1.0f) < 1e-3f);
    CHECK(M_Energy(0, 0.0f, 0.02f) < 1e-6f);

    // Spreads a modulated chorus across the sides.
    MidiSf2Effects_Reset(effects);
    M_Impulse(effects, false);
    const float left = M_Energy(0, 0.0f, 0.1f);
    const float right = M_Energy(1, 0.0f, 0.1f);
    CHECK(left > 0.4f);
    CHECK(right > 0.4f);
    MidiSf2Effects_Destroy(effects);
}

TEST(frees_what_it_allocates)
{
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SF2_EFFECTS *const effects = M_Create(22050, &allocator.allocator);
    MidiSf2Effects_Destroy(effects);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    CHECK_EQ_INT(allocator.size_errors, 0);

    MIDI_SF2_EFFECTS *none = nullptr;
    CHECK(!Result_Ignore(MidiSf2Effects_Create(0, &g_HeapAllocator, &none)));
    CHECK(none == nullptr);
}
