#include "midi/sf2/voice.h"

#include "core/base/utils.h"
#include "core/math/common.h"

#include <math.h>
#include <string.h>

// Is how often the envelopes, LFOs, pitch and filter move. The gain ramps
// between updates.
#define M_CONTROL_FRAMES 32

// Is the fade of MidiSf2Voice_Stop, in seconds.
#define M_STOP_SECONDS 0.005f

// Is the range of the volume envelope: 96 dB, in centibels.
#define M_ENVELOPE_CENTIBELS 960.0f

// Scales the bank's initial attenuation, as the EMU8000 and FluidSynth do.
// SoundFonts are voiced for it; the modulators keep their full amount.
#define M_ATTENUATION_FACTOR 0.4f

// Returns 2 to the power of timecents / 1200: a time in seconds, or a
// frequency ratio for cents.
static float M_Power(const float cents)
{
    return exp2f(cents / 1200.0f);
}

static float M_CentibelsToGain(const float centibels)
{
    return powf(10.0f, -centibels / 200.0f);
}

// Shapes a controller value from 0 to 1 by the curve, direction and
// polarity packed in the top bits of source, as SF2 2.04 section 8.2.1
// gives them.
static float M_Shape(const uint16_t source, float value)
{
    if (source & 0x100) {
        value = 1.0f - value;
    }
    const bool bipolar = (source & 0x200) != 0;
    const int type = source >> 10;
    if (bipolar && type != 0) {
        // A bipolar curve is the unipolar one mirrored about the centre.
        const float half = value * 2.0f - 1.0f;
        const float sign = half < 0.0f ? -1.0f : 1.0f;
        const uint16_t unipolar = (uint16_t)(source & ~0x300);
        return sign * M_Shape(unipolar, fabsf(half));
    }
    float shaped = value;
    if (type == 1 || type == 2) {
        // The concave curve rises as 20/96 dB of the squared distance from
        // full scale; the convex one is its mirror.
        const float x = type == 1 ? value : 1.0f - value;
        const float concave =
            x >= 1.0f ? 1.0f : -(40.0f / 96.0f) * log10f(1.0f - x);
        const float clamped = CLAMP(concave, 0.0f, 1.0f);
        shaped = type == 1 ? clamped : 1.0f - clamped;
    } else if (type == 3) {
        shaped = value >= 0.5f ? 1.0f : 0.0f;
    }
    return bipolar ? shaped * 2.0f - 1.0f : shaped;
}

// Returns the value of a modulator source for the voice, shaped.
static float M_GetSource(
    const MIDI_SF2_VOICE *const voice, const uint16_t source)
{
    const MIDI_SF2_CHANNEL_STATE *const channel = voice->channel;
    const int index = source & 0x7f;
    // Divides 7-bit values by 127, not by 128 as SF2 2.04 says, so that
    // full scale reaches 1, as in FluidSynth.
    float value = 0.0f;
    if (source & 0x80) {
        value = channel->controllers[index] / 127.0f;
    } else {
        const int velocity = voice->region->generators[MIDI_SF2_GEN_VELOCITY];
        switch (index) {
        case 0:
            // A missing source counts as 1, unshaped.
            return 1.0f;
        case 2:
            value = (velocity >= 0 ? velocity : voice->velocity) / 127.0f;
            break;
        case 3:
            value = voice->key / 127.0f;
            break;
        case 13:
            value = channel->channel_pressure / 127.0f;
            break;
        case 14:
            value = channel->pitch_wheel / 16384.0f;
            break;
        case 16:
            value = channel->pitch_wheel_range / 127.0f;
            break;
        default:
            // Poly pressure and linked sources are not sent.
            return 0.0f;
        }
    }
    return M_Shape(source, value);
}

static void M_ApplyModulators(MIDI_SF2_VOICE *const voice)
{
    const MIDI_SF2_REGION *const region = voice->region;
    for (int i = 0; i < MIDI_SF2_GEN_COUNT; i++) {
        voice->generators[i] =
            (float)(region->generators[i] + voice->channel->offsets[i]);
    }
    const MIDI_SF2_GENERATOR attenuation = MIDI_SF2_GEN_INITIAL_ATTENUATION;
    const float bank = (float)region->generators[attenuation];
    const float offset = (float)voice->channel->offsets[attenuation];
    voice->generators[attenuation] = M_ATTENUATION_FACTOR * bank + offset;
    for (uint32_t i = 0; i < region->modulator_count; i++) {
        const MIDI_SF2_MODULATOR *const modulator = &region->modulators[i];
        if (modulator->destination >= MIDI_SF2_GEN_COUNT) {
            continue;
        }
        float value = modulator->amount * M_GetSource(voice, modulator->source)
            * M_GetSource(voice, modulator->amount_source);
        if (modulator->transform == 2) {
            value = fabsf(value);
        }
        voice->generators[modulator->destination] += value;
    }
}

static float M_Generator(
    const MIDI_SF2_VOICE *const voice, const MIDI_SF2_GENERATOR generator,
    const float low, const float high)
{
    return CLAMP(voice->generators[generator], low, high);
}

// Returns the frames of a stage that lasts timecents, with the key scaling
// of hold and decay.
static float M_GetFrames(
    const MIDI_SF2_VOICE *const voice, const MIDI_SF2_GENERATOR generator,
    const float high, const MIDI_SF2_GENERATOR key_scale)
{
    float timecents = M_Generator(voice, generator, -12000.0f, high);
    if (key_scale != 0) {
        timecents += voice->generators[key_scale] * (60 - voice->key);
    }
    return M_Power(timecents) * (float)voice->sample_rate;
}

// Moves an envelope into stage, setting what the stage needs.
static void M_EnterStage(
    MIDI_SF2_VOICE *const voice, MIDI_SF2_ENVELOPE *const envelope,
    const MIDI_SF2_STAGE stage, const MIDI_SF2_GENERATOR first)
{
    // The generators of an envelope come in the order of its stages:
    // delay, attack, hold, decay, sustain, release, then the key scales.
    envelope->stage = stage;
    const MIDI_SF2_GENERATOR key_hold = first + 6;
    const MIDI_SF2_GENERATOR key_decay = first + 7;
    switch (stage) {
    case MIDI_SF2_STAGE_DELAY:
        envelope->frames_left = M_GetFrames(voice, first, 5000.0f, 0);
        envelope->level = 0.0f;
        break;
    case MIDI_SF2_STAGE_ATTACK:
        envelope->rate = 1.0f / M_GetFrames(voice, first + 1, 8000.0f, 0);
        break;
    case MIDI_SF2_STAGE_HOLD:
        envelope->level = 1.0f;
        envelope->frames_left =
            M_GetFrames(voice, first + 2, 5000.0f, key_hold);
        break;
    case MIDI_SF2_STAGE_DECAY:
        envelope->rate =
            1.0f / M_GetFrames(voice, first + 3, 8000.0f, key_decay);
        break;
    case MIDI_SF2_STAGE_SUSTAIN:
        envelope->level = envelope->sustain;
        break;
    case MIDI_SF2_STAGE_RELEASE:
        envelope->rate = 1.0f / M_GetFrames(voice, first + 5, 8000.0f, 0);
        break;
    case MIDI_SF2_STAGE_OFF:
        envelope->level = 0.0f;
        break;
    }
}

// Moves an envelope on by frames, through as many stages as they cover.
static void M_StepEnvelope(
    MIDI_SF2_VOICE *const voice, MIDI_SF2_ENVELOPE *const envelope,
    float frames, const MIDI_SF2_GENERATOR first)
{
    while (frames > 0.0f) {
        switch (envelope->stage) {
        case MIDI_SF2_STAGE_DELAY:
        case MIDI_SF2_STAGE_HOLD: {
            const float step = MIN(frames, envelope->frames_left);
            envelope->frames_left -= step;
            frames -= step;
            if (envelope->frames_left <= 0.0f) {
                const MIDI_SF2_STAGE next =
                    envelope->stage == MIDI_SF2_STAGE_DELAY
                    ? MIDI_SF2_STAGE_ATTACK
                    : MIDI_SF2_STAGE_DECAY;
                M_EnterStage(voice, envelope, next, first);
            }
            break;
        }
        case MIDI_SF2_STAGE_ATTACK: {
            const float step =
                MIN(frames, (1.0f - envelope->level) / envelope->rate);
            envelope->level += step * envelope->rate;
            frames -= step;
            if (envelope->level >= 1.0f - 1e-6f) {
                M_EnterStage(voice, envelope, MIDI_SF2_STAGE_HOLD, first);
            }
            break;
        }
        case MIDI_SF2_STAGE_DECAY: {
            const float distance = envelope->level - envelope->sustain;
            const float step = MIN(frames, distance / envelope->rate);
            envelope->level -= step * envelope->rate;
            frames -= step;
            if (envelope->level <= envelope->sustain + 1e-6f) {
                M_EnterStage(voice, envelope, MIDI_SF2_STAGE_SUSTAIN, first);
            }
            break;
        }
        case MIDI_SF2_STAGE_RELEASE:
            envelope->level -= frames * envelope->rate;
            frames = 0.0f;
            if (envelope->level <= 0.0f) {
                M_EnterStage(voice, envelope, MIDI_SF2_STAGE_OFF, first);
            }
            break;
        case MIDI_SF2_STAGE_SUSTAIN:
        case MIDI_SF2_STAGE_OFF:
            frames = 0.0f;
            break;
        }
    }
}

// Releases an envelope from where it is. A volume envelope still in its
// attack moves its linear level to the decibel scale first.
static void M_ReleaseEnvelope(
    MIDI_SF2_VOICE *const voice, MIDI_SF2_ENVELOPE *const envelope,
    const MIDI_SF2_GENERATOR first, const bool is_volume)
{
    if (envelope->stage == MIDI_SF2_STAGE_OFF) {
        return;
    }
    if (is_volume && envelope->stage <= MIDI_SF2_STAGE_ATTACK) {
        const float level =
            envelope->stage == MIDI_SF2_STAGE_DELAY ? 0.0f : envelope->level;
        const float centibels = level > 0.0f ? -200.0f * log10f(level) : 1e9f;
        envelope->level = MAX(1.0f - centibels / M_ENVELOPE_CENTIBELS, 0.0f);
    }
    M_EnterStage(voice, envelope, MIDI_SF2_STAGE_RELEASE, first);
}

static float M_GetVolumeGain(const MIDI_SF2_ENVELOPE *const envelope)
{
    switch (envelope->stage) {
    case MIDI_SF2_STAGE_OFF:
    case MIDI_SF2_STAGE_DELAY:
        return 0.0f;
    case MIDI_SF2_STAGE_ATTACK:
        return envelope->level;
    default:
        return M_CentibelsToGain(
            (1.0f - envelope->level) * M_ENVELOPE_CENTIBELS);
    }
}

static void M_StartLfo(
    MIDI_SF2_VOICE *const voice, MIDI_SF2_LFO *const lfo,
    const MIDI_SF2_GENERATOR delay, const MIDI_SF2_GENERATOR frequency)
{
    lfo->phase = 0.0f;
    lfo->value = 0.0f;
    lfo->delay_left = M_GetFrames(voice, delay, 5000.0f, 0);
    const float cents = M_Generator(voice, frequency, -16000.0f, 4500.0f);
    lfo->step = 8.176f * M_Power(cents) / (float)voice->sample_rate;
}

// Moves a triangle LFO on by frames. It starts at 0 and rises first.
static void M_StepLfo(MIDI_SF2_LFO *const lfo, float frames)
{
    if (lfo->delay_left > 0.0f) {
        const float step = MIN(frames, lfo->delay_left);
        lfo->delay_left -= step;
        frames -= step;
    }
    lfo->phase += frames * lfo->step;
    lfo->phase -= floorf(lfo->phase);
    const float phase = lfo->phase;
    if (phase < 0.25f) {
        lfo->value = 4.0f * phase;
    } else if (phase < 0.75f) {
        lfo->value = 2.0f - 4.0f * phase;
    } else {
        lfo->value = 4.0f * phase - 4.0f;
    }
}

// Sets a resonant low-pass biquad for the cutoff and resonance of the
// moment, or turns it off when it would pass everything.
static void M_SetFilter(MIDI_SF2_VOICE *const voice, const float cutoff_cents)
{
    const float resonance =
        M_Generator(voice, MIDI_SF2_GEN_INITIAL_FILTER_Q, 0.0f, 960.0f);
    if (cutoff_cents >= 13500.0f && resonance <= 0.0f) {
        voice->filtered = false;
        return;
    }
    const float rate = (float)voice->sample_rate;
    const float hertz = MIN(8.176f * M_Power(cutoff_cents), rate * 0.45f);
    // The resonance is the peak in dB over the DC gain; 3.01 dB of it is
    // the flat response.
    const float q = powf(10.0f, (resonance / 10.0f - 3.01f) / 20.0f);
    const float omega = MATH_TWO_PI * hertz / rate;
    const float alpha = sinf(omega) / (2.0f * q);
    const float cosine = cosf(omega);
    const float a0 = 1.0f + alpha;
    const float b1 = (1.0f - cosine) / a0;
    if (!voice->filtered) {
        voice->filter_state[0] = 0.0f;
        voice->filter_state[1] = 0.0f;
    }
    voice->filtered = true;
    voice->filter[0] = b1 * 0.5f;
    voice->filter[1] = b1;
    voice->filter[2] = b1 * 0.5f;
    voice->filter[3] = -2.0f * cosine / a0;
    voice->filter[4] = (1.0f - alpha) / a0;
}

// Updates everything that moves at control rate, for the next frames.
static void M_Control(MIDI_SF2_VOICE *const voice, const uint32_t frames)
{
    M_StepEnvelope(
        voice, &voice->volume_envelope, (float)frames,
        MIDI_SF2_GEN_DELAY_VOL_ENV);
    M_StepEnvelope(
        voice, &voice->modulation_envelope, (float)frames,
        MIDI_SF2_GEN_DELAY_MOD_ENV);
    M_StepLfo(&voice->modulation_lfo, (float)frames);
    M_StepLfo(&voice->vibrato_lfo, (float)frames);
    const float envelope = voice->modulation_envelope.level;
    const float modulation = voice->modulation_lfo.value;
    const float vibrato = voice->vibrato_lfo.value;
    const float *const generators = voice->generators;

    const int keynum = voice->region->generators[MIDI_SF2_GEN_KEYNUM];
    const int key = keynum >= 0 ? keynum : voice->key;
    const int root_override =
        voice->region->generators[MIDI_SF2_GEN_OVERRIDING_ROOT_KEY];
    const int original_key = voice->region->sample->original_key;
    const int root = root_override >= 0 ? root_override : original_key;
    const float cents =
        (float)(key - root) * generators[MIDI_SF2_GEN_SCALE_TUNING]
        + generators[MIDI_SF2_GEN_COARSE_TUNE] * 100.0f
        + generators[MIDI_SF2_GEN_FINE_TUNE] + voice->region->sample->correction
        + generators[MIDI_SF2_GEN_MOD_LFO_TO_PITCH] * modulation
        + generators[MIDI_SF2_GEN_VIB_LFO_TO_PITCH] * vibrato
        + generators[MIDI_SF2_GEN_MOD_ENV_TO_PITCH] * envelope;
    voice->step = (double)M_Power(cents) * voice->region->sample->sample_rate
        / voice->sample_rate;

    const float cutoff = generators[MIDI_SF2_GEN_INITIAL_FILTER_FC]
        + generators[MIDI_SF2_GEN_MOD_LFO_TO_FILTER_FC] * modulation
        + generators[MIDI_SF2_GEN_MOD_ENV_TO_FILTER_FC] * envelope;
    M_SetFilter(voice, CLAMP(cutoff, 1500.0f, 13500.0f));

    const float attenuation =
        M_Generator(voice, MIDI_SF2_GEN_INITIAL_ATTENUATION, 0.0f, 1440.0f)
        + generators[MIDI_SF2_GEN_MOD_LFO_TO_VOLUME] * modulation;
    const float target = M_CentibelsToGain(MAX(attenuation, 0.0f))
        * M_GetVolumeGain(&voice->volume_envelope);
    voice->gain_step = (target - voice->gain) / (float)frames;

    const float pan = M_Generator(voice, MIDI_SF2_GEN_PAN, -500.0f, 500.0f);
    const float angle = (pan + 500.0f) / 1000.0f * MATH_HALF_PI;
    voice->pan_left = cosf(angle);
    voice->pan_right = sinf(angle);
    voice->reverb =
        M_Generator(voice, MIDI_SF2_GEN_REVERB_EFFECTS_SEND, 0.0f, 1000.0f)
        / 1000.0f;
    voice->chorus =
        M_Generator(voice, MIDI_SF2_GEN_CHORUS_EFFECTS_SEND, 0.0f, 1000.0f)
        / 1000.0f;
}

static uint32_t M_Offset(
    const MIDI_SF2_VOICE *const voice, const uint32_t base,
    const MIDI_SF2_GENERATOR fine, const MIDI_SF2_GENERATOR coarse)
{
    const int64_t offset = (int64_t)voice->region->generators[fine]
        + (int64_t)voice->region->generators[coarse] * 32768;
    const MIDI_SF2_SAMPLE *const sample = voice->region->sample;
    const int64_t position = (int64_t)base + offset;
    return (uint32_t)CLAMP(
        position, (int64_t)sample->start, (int64_t)sample->end);
}

void MidiSf2Voice_Start(
    MIDI_SF2_VOICE *const voice, const MIDI_SF2_REGION *const region,
    const int16_t *const data, const MIDI_SF2_CHANNEL_STATE *const channel,
    const uint8_t key, const uint8_t velocity, const uint32_t sample_rate)
{
    memset(voice, 0, sizeof(*voice));
    voice->region = region;
    voice->channel = channel;
    voice->data = data;
    voice->key = key;
    voice->velocity = velocity;
    voice->sample_rate = sample_rate;
    M_ApplyModulators(voice);

    const MIDI_SF2_SAMPLE *const sample = region->sample;
    voice->start = M_Offset(
        voice, sample->start, MIDI_SF2_GEN_START_ADDRS_OFFSET,
        MIDI_SF2_GEN_START_ADDRS_COARSE_OFFSET);
    voice->end = M_Offset(
        voice, sample->end, MIDI_SF2_GEN_END_ADDRS_OFFSET,
        MIDI_SF2_GEN_END_ADDRS_COARSE_OFFSET);
    voice->loop_start = M_Offset(
        voice, sample->loop_start, MIDI_SF2_GEN_STARTLOOP_ADDRS_OFFSET,
        MIDI_SF2_GEN_STARTLOOP_ADDRS_COARSE_OFFSET);
    voice->loop_end = M_Offset(
        voice, sample->loop_end, MIDI_SF2_GEN_ENDLOOP_ADDRS_OFFSET,
        MIDI_SF2_GEN_ENDLOOP_ADDRS_COARSE_OFFSET);
    voice->position = voice->start;
    const int mode = region->generators[MIDI_SF2_GEN_SAMPLE_MODES] & 3;
    const bool loopable = voice->loop_end > voice->loop_start + 1
        && voice->loop_end <= voice->end && voice->loop_start >= voice->start;
    voice->loop_mode = loopable && (mode == 1 || mode == 3) ? mode : 0;

    MIDI_SF2_ENVELOPE *const volume = &voice->volume_envelope;
    const float sustain_centibels =
        M_Generator(voice, MIDI_SF2_GEN_SUSTAIN_VOL_ENV, 0.0f, 1440.0f);
    volume->sustain =
        MAX(1.0f - sustain_centibels / M_ENVELOPE_CENTIBELS, 0.0f);
    M_EnterStage(
        voice, volume, MIDI_SF2_STAGE_DELAY, MIDI_SF2_GEN_DELAY_VOL_ENV);
    MIDI_SF2_ENVELOPE *const modulation = &voice->modulation_envelope;
    modulation->sustain = 1.0f
        - M_Generator(voice, MIDI_SF2_GEN_SUSTAIN_MOD_ENV, 0.0f, 1000.0f)
            / 1000.0f;
    M_EnterStage(
        voice, modulation, MIDI_SF2_STAGE_DELAY, MIDI_SF2_GEN_DELAY_MOD_ENV);
    M_StartLfo(
        voice, &voice->modulation_lfo, MIDI_SF2_GEN_DELAY_MOD_LFO,
        MIDI_SF2_GEN_FREQ_MOD_LFO);
    M_StartLfo(
        voice, &voice->vibrato_lfo, MIDI_SF2_GEN_DELAY_VIB_LFO,
        MIDI_SF2_GEN_FREQ_VIB_LFO);
}

void MidiSf2Voice_Update(MIDI_SF2_VOICE *const voice)
{
    if (MidiSf2Voice_IsPlaying(voice)) {
        M_ApplyModulators(voice);
    }
}

void MidiSf2Voice_Release(MIDI_SF2_VOICE *const voice)
{
    if (!MidiSf2Voice_IsPlaying(voice) || voice->released) {
        return;
    }
    voice->released = true;
    M_ReleaseEnvelope(
        voice, &voice->volume_envelope, MIDI_SF2_GEN_DELAY_VOL_ENV, true);
    M_ReleaseEnvelope(
        voice, &voice->modulation_envelope, MIDI_SF2_GEN_DELAY_MOD_ENV, false);
}

void MidiSf2Voice_Stop(MIDI_SF2_VOICE *const voice)
{
    MidiSf2Voice_Release(voice);
    MIDI_SF2_ENVELOPE *const volume = &voice->volume_envelope;
    if (volume->stage == MIDI_SF2_STAGE_RELEASE) {
        const float frames = M_STOP_SECONDS * (float)voice->sample_rate;
        volume->rate = MAX(volume->rate, 1.0f / frames);
    }
}

bool MidiSf2Voice_IsPlaying(const MIDI_SF2_VOICE *const voice)
{
    return voice->region != nullptr
        && voice->volume_envelope.stage != MIDI_SF2_STAGE_OFF;
}

float MidiSf2Voice_GetGain(const MIDI_SF2_VOICE *const voice)
{
    return voice->gain;
}

// Returns the sample at index, following the loop past its end and reading
// silence past the end of the sample.
static float M_Fetch(
    const MIDI_SF2_VOICE *const voice, const bool looping, int64_t index)
{
    if (looping && index >= voice->loop_end) {
        index -= voice->loop_end - voice->loop_start;
    }
    if (index < voice->start || index >= voice->end) {
        return 0.0f;
    }
    return voice->data[index] / 32768.0f;
}

void MidiSf2Voice_Render(
    MIDI_SF2_VOICE *const voice, float *const dry, float *const reverb,
    float *const chorus, const size_t frames)
{
    for (size_t i = 0; i < frames && MidiSf2Voice_IsPlaying(voice); i++) {
        if (voice->control_left == 0) {
            voice->control_left = M_CONTROL_FRAMES;
            M_Control(voice, M_CONTROL_FRAMES);
        }
        voice->control_left--;
        const bool looping = voice->loop_mode == 1
            || (voice->loop_mode == 3 && !voice->released);
        const int64_t index = (int64_t)voice->position;
        const float t = (float)(voice->position - (double)index);
        const float before = M_Fetch(voice, looping, index - 1);
        const float x0 = M_Fetch(voice, looping, index);
        const float x1 = M_Fetch(voice, looping, index + 1);
        const float x2 = M_Fetch(voice, looping, index + 2);
        // Interpolates with a 4-point cubic Hermite spline.
        const float c1 = 0.5f * (x1 - before);
        const float c2 = before - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - before) + 1.5f * (x0 - x1);
        float sample = ((c3 * t + c2) * t + c1) * t + x0;
        if (voice->filtered) {
            const float *const f = voice->filter;
            float *const z = voice->filter_state;
            const float out = f[0] * sample + z[0];
            z[0] = f[1] * sample - f[3] * out + z[1];
            z[1] = f[2] * sample - f[4] * out;
            sample = out;
        }
        voice->gain += voice->gain_step;
        sample *= MAX(voice->gain, 0.0f);
        dry[i * 2] += sample * voice->pan_left;
        dry[i * 2 + 1] += sample * voice->pan_right;
        reverb[i] += sample * voice->reverb;
        chorus[i] += sample * voice->chorus;

        voice->position += voice->step;
        if (looping) {
            const double length = voice->loop_end - voice->loop_start;
            while (voice->position >= voice->loop_end) {
                voice->position -= length;
            }
        } else if (voice->position >= voice->end) {
            M_EnterStage(voice, &voice->volume_envelope, MIDI_SF2_STAGE_OFF, 0);
        }
    }
}
