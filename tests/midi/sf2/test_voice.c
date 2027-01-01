#include "tests/test.h"

#include "midi/sf2/voice.h"

#include <math.h>
#include <string.h>

#define M_RATE 48000
#define M_CHUNK 1024

static int16_t m_Data[256];

static const MIDI_SF2_SAMPLE m_Sample = {
    .start = 0,
    .end = 256,
    .loop_start = 16,
    .loop_end = 240,
    .sample_rate = M_RATE,
    .original_key = 60,
    .correction = 0,
};

static const MIDI_SF2_MODULATOR m_PitchWheel = {
    0x020e, MIDI_SF2_GEN_FINE_TUNE, 12700, 0x0010, 0,
};

static const MIDI_SF2_MODULATOR m_Volume = {
    0x0587, MIDI_SF2_GEN_INITIAL_ATTENUATION, 960, 0, 0,
};

// Returns a looped region of a constant sample, with the SF2 defaults.
static MIDI_SF2_REGION M_MakeRegion(void)
{
    for (size_t i = 0; i < 256; i++) {
        m_Data[i] = 16384;
    }
    MIDI_SF2_REGION region = {
        .key_high = 127,
        .velocity_high = 127,
        .sample = &m_Sample,
    };
    static const MIDI_SF2_GENERATOR timecents[] = {
        MIDI_SF2_GEN_DELAY_MOD_LFO,   MIDI_SF2_GEN_DELAY_VIB_LFO,
        MIDI_SF2_GEN_DELAY_MOD_ENV,   MIDI_SF2_GEN_ATTACK_MOD_ENV,
        MIDI_SF2_GEN_HOLD_MOD_ENV,    MIDI_SF2_GEN_DECAY_MOD_ENV,
        MIDI_SF2_GEN_RELEASE_MOD_ENV, MIDI_SF2_GEN_DELAY_VOL_ENV,
        MIDI_SF2_GEN_ATTACK_VOL_ENV,  MIDI_SF2_GEN_HOLD_VOL_ENV,
        MIDI_SF2_GEN_DECAY_VOL_ENV,   MIDI_SF2_GEN_RELEASE_VOL_ENV,
    };
    for (size_t i = 0; i < sizeof(timecents) / sizeof(timecents[0]); i++) {
        region.generators[timecents[i]] = -12000;
    }
    region.generators[MIDI_SF2_GEN_INITIAL_FILTER_FC] = 13500;
    region.generators[MIDI_SF2_GEN_KEYNUM] = -1;
    region.generators[MIDI_SF2_GEN_VELOCITY] = -1;
    region.generators[MIDI_SF2_GEN_SCALE_TUNING] = 100;
    region.generators[MIDI_SF2_GEN_OVERRIDING_ROOT_KEY] = -1;
    region.generators[MIDI_SF2_GEN_SAMPLE_MODES] = 1;
    return region;
}

static MIDI_SF2_CHANNEL_STATE M_MakeChannel(void)
{
    MIDI_SF2_CHANNEL_STATE channel = {
        .pitch_wheel = 8192,
        .pitch_wheel_range = 2.0f,
    };
    channel.controllers[7] = 127;
    return channel;
}

// Renders frames of the voice and returns the last left sample.
static float M_Render(MIDI_SF2_VOICE *const voice, size_t frames)
{
    static float dry[M_CHUNK * 2];
    static float reverb[M_CHUNK];
    static float chorus[M_CHUNK];
    float last = 0.0f;
    while (frames > 0) {
        const size_t count = frames < M_CHUNK ? frames : M_CHUNK;
        memset(dry, 0, sizeof(dry));
        MidiSf2Voice_Render(voice, dry, reverb, chorus, count);
        last = dry[(count - 1) * 2];
        frames -= count;
    }
    return last;
}

static bool M_IsNear(const float value, const float expected, const float error)
{
    return fabsf(value - expected) <= error * fabsf(expected);
}

TEST(plays_a_sample_at_the_pitch_of_the_key)
{
    const MIDI_SF2_REGION region = M_MakeRegion();
    const MIDI_SF2_CHANNEL_STATE channel = M_MakeChannel();
    MIDI_SF2_VOICE voice;
    MidiSf2Voice_Start(&voice, &region, m_Data, &channel, 60, 100, M_RATE);
    const float left = M_Render(&voice, 4096);
    CHECK(fabs(voice.step - 1.0) < 1e-6);
    CHECK(M_IsNear(left, 0.5f * sqrtf(0.5f), 0.01f));

    MIDI_SF2_REGION tuned = region;
    tuned.generators[MIDI_SF2_GEN_COARSE_TUNE] = -12;
    tuned.generators[MIDI_SF2_GEN_FINE_TUNE] = 50;
    MidiSf2Voice_Start(&voice, &tuned, m_Data, &channel, 84, 100, M_RATE);
    M_Render(&voice, 32);
    CHECK(fabs(voice.step - 2.0 * pow(2.0, 50.0 / 1200.0)) < 1e-4);
    CHECK(MidiSf2Voice_IsPlaying(&voice));
}

TEST(shapes_the_volume_envelope)
{
    MIDI_SF2_REGION region = M_MakeRegion();
    // Is an attack of 0.1 s, a decay of 1 s per 96 dB and a sustain of 48 dB.
    region.generators[MIDI_SF2_GEN_ATTACK_VOL_ENV] = -3986;
    region.generators[MIDI_SF2_GEN_DECAY_VOL_ENV] = 0;
    region.generators[MIDI_SF2_GEN_SUSTAIN_VOL_ENV] = 480;
    region.generators[MIDI_SF2_GEN_RELEASE_VOL_ENV] = 0;
    const MIDI_SF2_CHANNEL_STATE channel = M_MakeChannel();
    MIDI_SF2_VOICE voice;
    MidiSf2Voice_Start(&voice, &region, m_Data, &channel, 60, 100, M_RATE);

    M_Render(&voice, 2400);
    CHECK(M_IsNear(MidiSf2Voice_GetGain(&voice), 0.4975f, 0.02f));
    M_Render(&voice, 14400);
    CHECK(M_IsNear(
        MidiSf2Voice_GetGain(&voice), powf(10.0f, -239.5f / 200.0f), 0.03f));
    M_Render(&voice, 21600);
    CHECK(M_IsNear(MidiSf2Voice_GetGain(&voice), powf(10.0f, -2.4f), 0.01f));

    // Releases from 48 dB down to 96 dB in half a second.
    MidiSf2Voice_Release(&voice);
    M_Render(&voice, 22400);
    CHECK(MidiSf2Voice_IsPlaying(&voice));
    M_Render(&voice, 3200);
    CHECK(!MidiSf2Voice_IsPlaying(&voice));
}

TEST(applies_modulators_from_the_channel)
{
    MIDI_SF2_REGION region = M_MakeRegion();
    const MIDI_SF2_MODULATOR modulators[] = { m_PitchWheel, m_Volume };
    region.modulators = modulators;
    region.modulator_count = 2;
    MIDI_SF2_CHANNEL_STATE channel = M_MakeChannel();
    channel.pitch_wheel = 16383;
    channel.controllers[7] = 64;
    MIDI_SF2_VOICE voice;
    MidiSf2Voice_Start(&voice, &region, m_Data, &channel, 60, 100, M_RATE);
    M_Render(&voice, 512);
    const double full = 2.0 * 16383.0 / 16384.0 - 1.0;
    CHECK(fabs(voice.step - pow(2.0, 200.0 * full / 1200.0)) < 1e-4);
    // Maps half volume through the concave curve to 119 cB.
    CHECK(M_IsNear(MidiSf2Voice_GetGain(&voice), 0.2540f, 0.01f));

    channel.pitch_wheel = 0;
    channel.controllers[7] = 127;
    MidiSf2Voice_Update(&voice);
    M_Render(&voice, 512);
    CHECK(fabs(voice.step - pow(2.0, -200.0 / 1200.0)) < 1e-4);
    CHECK(MidiSf2Voice_GetGain(&voice) > 0.99f);
}

TEST(plays_to_the_end_of_the_sample)
{
    MIDI_SF2_REGION region = M_MakeRegion();
    region.generators[MIDI_SF2_GEN_RELEASE_VOL_ENV] = 1200;
    const MIDI_SF2_CHANNEL_STATE channel = M_MakeChannel();
    MIDI_SF2_VOICE voice;

    // Plays a sample without a loop once.
    region.generators[MIDI_SF2_GEN_SAMPLE_MODES] = 0;
    MidiSf2Voice_Start(&voice, &region, m_Data, &channel, 60, 100, M_RATE);
    M_Render(&voice, 255);
    CHECK(MidiSf2Voice_IsPlaying(&voice));
    M_Render(&voice, 1);
    CHECK(!MidiSf2Voice_IsPlaying(&voice));

    // Loops until the release, then plays out the rest of the sample.
    region.generators[MIDI_SF2_GEN_SAMPLE_MODES] = 3;
    MidiSf2Voice_Start(&voice, &region, m_Data, &channel, 60, 100, M_RATE);
    M_Render(&voice, 4096);
    CHECK(MidiSf2Voice_IsPlaying(&voice));
    MidiSf2Voice_Release(&voice);
    M_Render(&voice, 256);
    CHECK(!MidiSf2Voice_IsPlaying(&voice));

    // Keeps looping through the release of a loop mode 1 sample.
    region.generators[MIDI_SF2_GEN_SAMPLE_MODES] = 1;
    MidiSf2Voice_Start(&voice, &region, m_Data, &channel, 60, 100, M_RATE);
    M_Render(&voice, 64);
    MidiSf2Voice_Release(&voice);
    M_Render(&voice, 4096);
    CHECK(MidiSf2Voice_IsPlaying(&voice));
}

TEST(stops_within_milliseconds)
{
    MIDI_SF2_REGION region = M_MakeRegion();
    region.generators[MIDI_SF2_GEN_RELEASE_VOL_ENV] = 2400;
    const MIDI_SF2_CHANNEL_STATE channel = M_MakeChannel();
    MIDI_SF2_VOICE voice;
    MidiSf2Voice_Start(&voice, &region, m_Data, &channel, 60, 100, M_RATE);
    M_Render(&voice, 1024);
    MidiSf2Voice_Stop(&voice);
    M_Render(&voice, 192);
    CHECK(MidiSf2Voice_IsPlaying(&voice));
    M_Render(&voice, 160);
    CHECK(!MidiSf2Voice_IsPlaying(&voice));
}

TEST(filters_high_frequencies)
{
    MIDI_SF2_REGION region = M_MakeRegion();
    // Alternates the sample, the highest frequency it can hold.
    region.generators[MIDI_SF2_GEN_INITIAL_FILTER_FC] = 6000;
    const MIDI_SF2_CHANNEL_STATE channel = M_MakeChannel();
    MIDI_SF2_VOICE voice;
    MidiSf2Voice_Start(&voice, &region, m_Data, &channel, 60, 100, M_RATE);
    for (size_t i = 0; i < 256; i++) {
        m_Data[i] = i % 2 == 0 ? 16384 : -16384;
    }
    const float left = M_Render(&voice, 4096);
    CHECK(fabsf(left) < 0.01f);
}
