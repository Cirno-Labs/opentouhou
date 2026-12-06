#pragma once

#include "pc98/mdrv/types.h"

// Plays MDRV98's FM, rhythm and SSG voices: programs, volume, pitch, pan,
// software LFOs and SSG envelopes, as a track's commands set them.

typedef struct {
    uint8_t mask;
    uint8_t algorithm;
    uint8_t dt_mul[4];
    uint8_t tl[4];
    uint8_t ks_ar[4];
    uint8_t am_dr[4];
    uint8_t sr[4];
    uint8_t sl_rr[4];
} MDRV_FM_PROGRAM;

typedef struct {
    uint8_t initial;
    uint8_t attack;
    uint8_t decay;
    uint8_t sustain;
    uint8_t sustain_rate;
    uint8_t release;
} MDRV_SSG_PROGRAM;

typedef struct {
    uint8_t speed;
    uint8_t depth;
    uint8_t step;
    uint8_t delay;
    uint8_t phase;
    uint8_t depth_work;
    uint8_t delay_work;
    bool enabled;
    bool ramp;
} MDRV_LFO;

typedef struct {
    uint16_t pitch;
    uint16_t portamento;
    uint8_t volume;
    uint8_t attenuation;
    uint8_t program;
    uint8_t pan;
    uint8_t hardware_lfo;
    uint8_t algorithm;
    uint8_t mask;
    uint8_t tl[4];
    uint8_t octave;
    uint8_t noise_mode;
    uint8_t previous_volume;
    uint8_t envelope_step;
    uint8_t envelope_wait;
    uint8_t envelope_target;
    uint8_t envelope_level;
    uint8_t envelope_stage;
    int8_t detune;
    int8_t transpose;
    bool envelope;
    bool portamento_enabled;
    MDRV_LFO pitch_lfo;
    MDRV_LFO volume_lfo;
} MDRV_VOICE;

// Returns the voice a track plays.
MDRV_VOICE *MdrvVoice_Get(MDRV *mdrv, const MDRV_TRACK_STATE *track);

// Resets the controls of every voice and the effect tracks, and ends a fade.
// Effect voices inherit the music SSG voices.
void MdrvVoice_ResetControls(MDRV *mdrv);

// Runs a voice's periodic work, or only its envelope for an ended music SSG
// voice.
void MdrvVoice_Clock(MDRV *mdrv, const MDRV_TRACK_STATE *track);

// Selects a program (EB) from its encoded byte, whose low six bits
// number it in the song's bank.
void MdrvVoice_SetProgram(
    MDRV *mdrv, const MDRV_TRACK_STATE *track, uint8_t encoded);

// Starts a note, or a portamento (F2) with its pitch and signed delta in
// params; legato skips the key-on and the envelope restart.
void MdrvVoice_StartNote(
    MDRV *mdrv, const MDRV_TRACK_STATE *track, uint8_t opcode,
    const uint8_t *params, bool legato);

// Rests: ends the portamento and runs the voice's tail.
void MdrvVoice_Rest(MDRV *mdrv, const MDRV_TRACK_STATE *track);

// Keys off the voice, or starts the release of an SSG envelope.
void MdrvVoice_KeyOff(MDRV *mdrv, const MDRV_TRACK_STATE *track);

// Sets the volume (EC, F4, F5), or for the rhythm track with EC also
// its drum levels, from the command's parameters p.
void MdrvVoice_SetVolume(
    MDRV *mdrv, const MDRV_TRACK_STATE *track, uint8_t opcode,
    const uint8_t *p);

// Sets a pitch LFO (ED, FB ramp) or volume LFO (E8, FC ramp).
void MdrvVoice_SetLfo(
    MDRV *mdrv, const MDRV_TRACK_STATE *track, uint8_t opcode,
    const uint8_t *p);

// Sets the YM2608's hardware LFO (FD) from its parameters p.
void MdrvVoice_SetHardwareLfo(
    MDRV *mdrv, const MDRV_TRACK_STATE *track, const uint8_t *p);

// Sets an SSG voice's noise or another voice's pitch LFO delay (EF).
void MdrvVoice_SetDelayNoise(
    MDRV *mdrv, const MDRV_TRACK_STATE *track, uint8_t value);

// Sets an FM pan or a rhythm drum's pan (F1) from its parameters p.
void MdrvVoice_SetPan(
    MDRV *mdrv, const MDRV_TRACK_STATE *track, const uint8_t *p);

// Ends a track. An ended effect returns its SSG channel's mixer and noise
// settings to the music and mutes the channel.
void MdrvVoice_EndTrack(MDRV *mdrv, const MDRV_TRACK_STATE *track);
