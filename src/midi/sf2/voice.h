#pragma once

#include "core/base/types.h"
#include "midi/sf2/bank.h"

// Plays one region of a bank for one note: the sample, its envelopes, LFOs,
// filter and pan, with the modulators reading the channel's controllers.

// Is the state of a MIDI channel that the voices on it read.
typedef struct {
    uint8_t controllers[128];
    uint8_t channel_pressure;
    // Is the pitch wheel, from 0 to 16383 with 8192 at the centre.
    uint16_t pitch_wheel;
    // Is the pitch wheel range in semitones.
    float pitch_wheel_range;
    // Holds what the channel adds to each generator, in its units, from
    // tuning and NRPN.
    int32_t offsets[MIDI_SF2_GEN_COUNT];
} MIDI_SF2_CHANNEL_STATE;

// Is where a voice is in its volume envelope.
typedef enum {
    MIDI_SF2_STAGE_OFF,
    MIDI_SF2_STAGE_DELAY,
    MIDI_SF2_STAGE_ATTACK,
    MIDI_SF2_STAGE_HOLD,
    MIDI_SF2_STAGE_DECAY,
    MIDI_SF2_STAGE_SUSTAIN,
    MIDI_SF2_STAGE_RELEASE,
} MIDI_SF2_STAGE;

// Is an envelope. Its level is linear in the attack and on a 0 to 1 scale
// of 96 dB after it for the volume envelope.
typedef struct {
    MIDI_SF2_STAGE stage;
    float level;
    // Counts the frames left in the stage, for delay and hold.
    float frames_left;
    // Is what the level moves by each frame in the stage.
    float rate;
    float sustain;
} MIDI_SF2_ENVELOPE;

typedef struct {
    float phase;
    float step;
    float delay_left;
    float value;
} MIDI_SF2_LFO;

// Is a voice. Its fields belong to voice.c; the synth holds an array of
// them.
typedef struct {
    const MIDI_SF2_REGION *region;
    const MIDI_SF2_CHANNEL_STATE *channel;
    const int16_t *data;
    uint32_t sample_rate;
    uint8_t key;
    uint8_t velocity;
    bool released;
    // Holds each generator with the channel offsets and the modulators
    // applied.
    float generators[MIDI_SF2_GEN_COUNT];
    double position;
    uint32_t start;
    uint32_t end;
    uint32_t loop_start;
    uint32_t loop_end;
    int loop_mode;
    MIDI_SF2_ENVELOPE volume_envelope;
    MIDI_SF2_ENVELOPE modulation_envelope;
    MIDI_SF2_LFO modulation_lfo;
    MIDI_SF2_LFO vibrato_lfo;
    // Counts the frames until the next control update.
    uint32_t control_left;
    double step;
    float gain;
    float gain_step;
    float pan_left;
    float pan_right;
    float reverb;
    float chorus;
    bool filtered;
    float filter[5];
    float filter_state[2];
} MIDI_SF2_VOICE;

// Starts voice on a note of the region. data is the bank's sample data.
// The channel state must outlive the voice.
void MidiSf2Voice_Start(
    MIDI_SF2_VOICE *voice, const MIDI_SF2_REGION *region, const int16_t *data,
    const MIDI_SF2_CHANNEL_STATE *channel, uint8_t key, uint8_t velocity,
    uint32_t sample_rate);

// Applies a change of the channel state to the voice.
void MidiSf2Voice_Update(MIDI_SF2_VOICE *voice);

// Lets the voice go: its envelopes move to their release.
void MidiSf2Voice_Release(MIDI_SF2_VOICE *voice);

// Fades the voice out within a few milliseconds.
void MidiSf2Voice_Stop(MIDI_SF2_VOICE *voice);

bool MidiSf2Voice_IsPlaying(const MIDI_SF2_VOICE *voice);

// Returns the voice's current gain, for choosing which voice to steal.
float MidiSf2Voice_GetGain(const MIDI_SF2_VOICE *voice);

// Adds frames of the voice into dry, as interleaved stereo, and into the
// reverb and chorus sends, as mono.
void MidiSf2Voice_Render(
    MIDI_SF2_VOICE *voice, float *dry, float *reverb, float *chorus,
    size_t frames);
