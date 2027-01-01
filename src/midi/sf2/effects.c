#include "midi/sf2/effects.h"

#include "core/base/assert.h"
#include "core/math/common.h"

#include <math.h>

// The reverb is Freeverb: per side, eight damped feedback combs in
// parallel, then four allpasses in series. Its delays are in frames at
// 44100 Hz and scale with the sample rate.
#define M_COMB_COUNT 8
#define M_ALLPASS_COUNT 4
#define M_STEREO_SPREAD 23
#define M_REVERB_INPUT_GAIN 0.015f
#define M_ALLPASS_FEEDBACK 0.5f

static const uint32_t m_CombFrames[M_COMB_COUNT] = {
    1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617,
};

static const uint32_t m_AllpassFrames[M_ALLPASS_COUNT] = {
    556,
    441,
    341,
    225,
};

// Is the echo of the delay reverb types, in seconds.
#define M_ECHO_SECONDS 0.25f

// Is the longest chorus delay, in seconds, the base and the depth together.
#define M_CHORUS_SECONDS 0.05f

typedef struct {
    float *buffer;
    uint32_t size;
    uint32_t index;
    float filter;
} M_LINE;

typedef struct {
    // Is the comb feedback: how long the tail lasts.
    float room;
    // Is how much each pass through a comb loses its highs.
    float damp;
    float wet;
    // Is the feedback of the echo, for the delay types; 0 uses the combs.
    float echo_feedback;
    bool ping_pong;
} M_REVERB_PARAMS;

// Approximates the GS reverb types with Freeverb settings and echoes.
static const M_REVERB_PARAMS m_ReverbParams[MIDI_SF2_REVERB_TYPE_COUNT] = {
    [MIDI_SF2_REVERB_ROOM_1] = { 0.70f, 0.60f, 0.9f, 0.0f, false },
    [MIDI_SF2_REVERB_ROOM_2] = { 0.76f, 0.50f, 0.9f, 0.0f, false },
    [MIDI_SF2_REVERB_ROOM_3] = { 0.82f, 0.45f, 0.9f, 0.0f, false },
    [MIDI_SF2_REVERB_HALL_1] = { 0.88f, 0.40f, 1.0f, 0.0f, false },
    [MIDI_SF2_REVERB_HALL_2] = { 0.91f, 0.35f, 1.0f, 0.0f, false },
    [MIDI_SF2_REVERB_PLATE] = { 0.86f, 0.15f, 1.0f, 0.0f, false },
    [MIDI_SF2_REVERB_DELAY] = { 0.0f, 0.3f, 0.5f, 0.45f, false },
    [MIDI_SF2_REVERB_PANNING_DELAY] = { 0.0f, 0.3f, 0.5f, 0.45f, true },
};

typedef struct {
    // Is the base delay, in seconds.
    float delay;
    // Is how far the LFO moves the delay either way, in seconds.
    float depth;
    float rate;
    float feedback;
    float wet;
} M_CHORUS_PARAMS;

// Approximates the GS chorus types with a modulated delay.
// clang-format off
static const M_CHORUS_PARAMS m_ChorusParams[MIDI_SF2_CHORUS_TYPE_COUNT] = {
    [MIDI_SF2_CHORUS_1] = { 0.008f, 0.0020f, 0.40f, 0.00f, 1.0f },
    [MIDI_SF2_CHORUS_2] = { 0.010f, 0.0025f, 0.50f, 0.10f, 1.0f },
    [MIDI_SF2_CHORUS_3] = { 0.012f, 0.0030f, 0.40f, 0.05f, 1.0f },
    [MIDI_SF2_CHORUS_4] = { 0.014f, 0.0035f, 0.30f, 0.05f, 1.0f },
    [MIDI_SF2_CHORUS_FEEDBACK] = { 0.012f, 0.0030f, 0.40f, 0.50f, 0.8f },
    [MIDI_SF2_CHORUS_FLANGER] = { 0.002f, 0.0015f, 0.25f, 0.60f, 0.8f },
    [MIDI_SF2_CHORUS_SHORT_DELAY] = { 0.020f, 0.0f, 0.0f, 0.00f, 1.0f },
    [MIDI_SF2_CHORUS_SHORT_DELAY_FEEDBACK] = { 0.020f, 0.0f, 0.0f, 0.50f, 0.8f },
};
// clang-format on

struct MIDI_SF2_EFFECTS {
    const ALLOCATOR *allocator;
    uint32_t sample_rate;
    // Holds every delay line's samples in one block.
    float *pool;
    size_t pool_size;
    M_LINE combs[2][M_COMB_COUNT];
    M_LINE allpasses[2][M_ALLPASS_COUNT];
    M_LINE echoes[2];
    M_LINE chorus;
    const M_REVERB_PARAMS *reverb;
    const M_CHORUS_PARAMS *chorus_params;
    // Is the chorus LFO phase, from 0 to 1.
    float chorus_phase;
};

static uint32_t M_Scale(
    const MIDI_SF2_EFFECTS *const effects, const uint32_t frames)
{
    const uint64_t scaled = (uint64_t)frames * effects->sample_rate / 44100;
    return scaled > 0 ? (uint32_t)scaled : 1;
}

// Gives each line its part of the pool, or only counts the pool's size
// when the pool is not there yet.
static size_t M_LayOut(MIDI_SF2_EFFECTS *const effects)
{
    size_t used = 0;
    M_LINE *lines[2 * (M_COMB_COUNT + M_ALLPASS_COUNT + 1) + 1];
    uint32_t sizes[sizeof(lines) / sizeof(lines[0])];
    size_t count = 0;
    for (int side = 0; side < 2; side++) {
        const uint32_t spread = side * M_STEREO_SPREAD;
        for (int i = 0; i < M_COMB_COUNT; i++) {
            lines[count] = &effects->combs[side][i];
            sizes[count++] = M_Scale(effects, m_CombFrames[i] + spread);
        }
        for (int i = 0; i < M_ALLPASS_COUNT; i++) {
            lines[count] = &effects->allpasses[side][i];
            sizes[count++] = M_Scale(effects, m_AllpassFrames[i] + spread);
        }
        lines[count] = &effects->echoes[side];
        sizes[count++] = (uint32_t)(M_ECHO_SECONDS * effects->sample_rate) + 1;
    }
    lines[count] = &effects->chorus;
    sizes[count++] = (uint32_t)(M_CHORUS_SECONDS * effects->sample_rate) + 4;
    for (size_t i = 0; i < count; i++) {
        if (effects->pool != nullptr) {
            *lines[i] =
                (M_LINE) { .buffer = effects->pool + used, .size = sizes[i] };
        }
        used += sizes[i];
    }
    return used;
}

RESULT MidiSf2Effects_Create(
    const uint32_t sample_rate, const ALLOCATOR *const allocator,
    MIDI_SF2_EFFECTS **const out)
{
    *out = nullptr;
    FAIL_IF(sample_rate == 0, "SF2 effects need a sample rate");
    MIDI_SF2_EFFECTS *const effects =
        Allocator_AllocZ(allocator, sizeof(*effects));
    effects->allocator = allocator;
    effects->sample_rate = sample_rate;
    effects->pool_size = M_LayOut(effects);
    effects->pool =
        Allocator_AllocZ(allocator, effects->pool_size * sizeof(float));
    M_LayOut(effects);
    MidiSf2Effects_Reset(effects);
    *out = effects;
    return OK;
}

void MidiSf2Effects_Destroy(MIDI_SF2_EFFECTS *const effects)
{
    if (effects == nullptr) {
        return;
    }
    const ALLOCATOR *const allocator = effects->allocator;
    Allocator_Free(
        allocator, effects->pool, effects->pool_size * sizeof(float));
    Allocator_Free(allocator, effects, sizeof(*effects));
}

void MidiSf2Effects_SetReverbType(
    MIDI_SF2_EFFECTS *const effects, const MIDI_SF2_REVERB_TYPE type)
{
    ASSERT(type < MIDI_SF2_REVERB_TYPE_COUNT);
    effects->reverb = &m_ReverbParams[type];
}

void MidiSf2Effects_SetChorusType(
    MIDI_SF2_EFFECTS *const effects, const MIDI_SF2_CHORUS_TYPE type)
{
    ASSERT(type < MIDI_SF2_CHORUS_TYPE_COUNT);
    effects->chorus_params = &m_ChorusParams[type];
}

void MidiSf2Effects_Reset(MIDI_SF2_EFFECTS *const effects)
{
    for (size_t i = 0; i < effects->pool_size; i++) {
        effects->pool[i] = 0.0f;
    }
    M_LayOut(effects);
    effects->chorus_phase = 0.0f;
    MidiSf2Effects_SetReverbType(effects, MIDI_SF2_REVERB_HALL_2);
    MidiSf2Effects_SetChorusType(effects, MIDI_SF2_CHORUS_3);
}

static float M_Comb(
    M_LINE *const line, const float input, const float room, const float damp)
{
    const float output = line->buffer[line->index];
    line->filter = output * (1.0f - damp) + line->filter * damp;
    line->buffer[line->index] = input + line->filter * room;
    line->index = line->index + 1 == line->size ? 0 : line->index + 1;
    return output;
}

static float M_Allpass(M_LINE *const line, const float input)
{
    const float delayed = line->buffer[line->index];
    line->buffer[line->index] = input + delayed * M_ALLPASS_FEEDBACK;
    line->index = line->index + 1 == line->size ? 0 : line->index + 1;
    return delayed - input;
}

// Returns the sample written frames ago, between samples by linear
// interpolation.
static float M_Tap(const M_LINE *const line, const float frames)
{
    const float position = (float)line->index - frames + (float)line->size;
    const uint32_t whole = (uint32_t)position;
    const float fraction = position - (float)whole;
    const float a = line->buffer[whole % line->size];
    const float b = line->buffer[(whole + 1) % line->size];
    return a + (b - a) * fraction;
}

static void M_Write(M_LINE *const line, const float value)
{
    line->buffer[line->index] = value;
    line->index = line->index + 1 == line->size ? 0 : line->index + 1;
}

// Returns one side of the reverb for an input sample.
static float M_Reverb(
    MIDI_SF2_EFFECTS *const effects, const int side, const float input)
{
    const M_REVERB_PARAMS *const params = effects->reverb;
    float output = 0.0f;
    for (int i = 0; i < M_COMB_COUNT; i++) {
        M_LINE *const comb = &effects->combs[side][i];
        output += M_Comb(comb, input, params->room, params->damp);
    }
    for (int i = 0; i < M_ALLPASS_COUNT; i++) {
        output = M_Allpass(&effects->allpasses[side][i], output);
    }
    return output * params->wet;
}

void MidiSf2Effects_Process(
    MIDI_SF2_EFFECTS *const effects, const float *const reverb,
    const float *const chorus, float *const out, const size_t frames)
{
    const M_REVERB_PARAMS *const params = effects->reverb;
    const M_CHORUS_PARAMS *const chorus_params = effects->chorus_params;
    const float rate = (float)effects->sample_rate;
    const float base = chorus_params->delay * rate;
    const float depth = chorus_params->depth * rate;
    const float phase_step = chorus_params->rate / rate;
    for (size_t i = 0; i < frames; i++) {
        const float input = reverb[i] * M_REVERB_INPUT_GAIN;
        float left = 0.0f;
        float right = 0.0f;
        if (params->echo_feedback > 0.0f) {
            // Echoes on each side, or back and forth for panning delay.
            const float echo_left =
                effects->echoes[0].buffer[effects->echoes[0].index];
            const float echo_right =
                effects->echoes[1].buffer[effects->echoes[1].index];
            const float feedback = params->echo_feedback;
            const float back_left = params->ping_pong ? echo_right : echo_left;
            const float back_right = params->ping_pong ? echo_left : echo_right;
            const float send = reverb[i] * 0.5f;
            M_Write(&effects->echoes[0], send + back_left * feedback);
            M_Write(
                &effects->echoes[1],
                (params->ping_pong ? 0.0f : send) + back_right * feedback);
            left = echo_left * params->wet;
            right = echo_right * params->wet;
        } else {
            left = M_Reverb(effects, 0, input);
            right = M_Reverb(effects, 1, input);
        }

        // Reads the chorus at two taps whose LFOs are a quarter turn apart.
        const float phase = effects->chorus_phase;
        const float lfo_left = sinf(MATH_TWO_PI * phase);
        const float lfo_right = cosf(MATH_TWO_PI * phase);
        const float tap_left =
            M_Tap(&effects->chorus, base + depth * lfo_left + 1.0f);
        const float tap_right =
            M_Tap(&effects->chorus, base + depth * lfo_right + 1.0f);
        const float feedback =
            (tap_left + tap_right) * 0.5f * chorus_params->feedback;
        M_Write(&effects->chorus, chorus[i] + feedback);
        effects->chorus_phase += phase_step;
        effects->chorus_phase -= floorf(effects->chorus_phase);

        out[i * 2] += left + tap_left * chorus_params->wet;
        out[i * 2 + 1] += right + tap_right * chorus_params->wet;
    }
}
