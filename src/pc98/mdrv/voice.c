// Derives the driver from Regulus's MDRV2 3.4f documentation, compiled author
// examples and an analysis of TH01's driver, with command sizes from
// HertzDevil's MDT decoder. Contains no driver source or machine code.
// References: https://www.vector.co.jp/soft/dos/art/se018677.html and
// https://gist.github.com/HertzDevil/036304c692b0f26b7a9d7cfe1126a0ac

#include "pc98/mdrv/voice.h"

#include "pc98/mdrv/chip.h"
#include "pc98/mdrv/driver.h"

#include <string.h>

static const uint16_t m_FmPitch[12] = {
    0x26a, 0x28f, 0x2b6, 0x2df, 0x30b, 0x339,
    0x36a, 0x39e, 0x3d5, 0x410, 0x44e, 0x48f,
};

static const uint16_t m_SsgPitch[12] = {
    0xee8, 0xe12, 0xd48, 0xc89, 0xbd5, 0xb2b,
    0xa8a, 0x9f3, 0x964, 0x8dd, 0x85e, 0x7e6,
};

static uint8_t M_Channel(const MDRV_TRACK_STATE *const track)
{
    if (track->channel == 0x10) {
        // Retain the IRQ index after the PCM slot.
        return 4;
    }
    return (track->channel & 0x80) != 0 //
        ? (track->channel & 7) % 3
        : track->channel & 3;
}

static uint8_t M_EffectSlot(const MDRV_TRACK_STATE *const track)
{
    return (track->channel & 3) % 3;
}

MDRV_VOICE *MdrvVoice_Get(MDRV *const mdrv, const MDRV_TRACK_STATE *const track)
{
    if (track->effect) {
        return &mdrv->effect[M_EffectSlot(track)];
    }
    const size_t slot = (track->channel & 0x80) != 0 //
        ? track->channel & 7
        : (track->channel & 0x40) != 0 //
            ? 7 + M_Channel(track)
            : 6;
    return &mdrv->music[slot];
}

static MDRV_SSG_PROGRAM *M_Pattern(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track)
{
    return &mdrv->patterns
                [track->effect ? 3 + M_EffectSlot(track) : M_Channel(track)];
}

static void M_ResetVoice(MDRV_VOICE *const voice)
{
    voice->attenuation = 0;
    voice->previous_volume = 0;
    voice->hardware_lfo = 0;
    voice->detune = 0;
    voice->transpose = 0;
    voice->pan = 0xc0;
    memset(voice->tl, 0, sizeof(voice->tl));
    voice->envelope_step = 0;
    voice->envelope_wait = 0;
    voice->envelope_target = 0;
    voice->envelope_level = 0;
    voice->envelope = false;
    voice->envelope_stage = 0;
    voice->portamento_enabled = false;
    voice->pitch_lfo.enabled = false;
    voice->pitch_lfo.ramp = false;
    voice->volume_lfo.enabled = false;
    voice->volume_lfo.ramp = false;
}

static void M_ResetEffectTrack(
    MDRV_TRACK_STATE *const track, const uint8_t channel)
{
    *track = (MDRV_TRACK_STATE) {
        .channel = channel,
        .position = MDRV_NO_POSITION,
        .return_position = MDRV_NO_POSITION,
        .repeat_one_end = MDRV_NO_POSITION,
        .gate = 8,
    };
}

void MdrvVoice_ResetControls(MDRV *const mdrv)
{
    for (size_t i = 0; i < 10; i++) {
        M_ResetVoice(&mdrv->music[i]);
    }
    for (size_t i = 0; i < 3; i++) {
        mdrv->effect[i] = mdrv->music[7 + i];
        M_ResetEffectTrack(&mdrv->effect_sequence.tracks[2 - i], 0x40 + i);
    }
    mdrv->fading = false;
    mdrv->fade_amount = 0;
}

static uint8_t M_Tl(
    const MDRV *const mdrv, const MDRV_VOICE *const voice, const uint8_t base)
{
    const uint8_t balance = mdrv->fm_balance;
    const uint8_t effective =
        voice->volume < balance ? 0 : voice->volume - balance;
    const uint8_t tl = base + (uint8_t)(127 - effective) + voice->attenuation;
    return tl >= 128 ? 127 : tl;
}

static void M_Volume(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    const MDRV_VOICE *const voice)
{
    const uint8_t channel = M_Channel(track);
    if ((track->channel & 0x80) != 0) {
        const uint8_t algorithm = voice->algorithm & 7;
        MdrvChip_WriteTrack(
            mdrv, track, 0x4c + channel, M_Tl(mdrv, voice, voice->tl[3]),
            false);
        if (algorithm >= 4) {
            MdrvChip_WriteTrack(
                mdrv, track, 0x48 + channel, M_Tl(mdrv, voice, voice->tl[2]),
                false);
        }
        if (algorithm >= 5) {
            MdrvChip_WriteTrack(
                mdrv, track, 0x44 + channel, M_Tl(mdrv, voice, voice->tl[1]),
                false);
        }
        if (algorithm == 7) {
            MdrvChip_WriteTrack(
                mdrv, track, 0x40 + channel, M_Tl(mdrv, voice, voice->tl[0]),
                false);
        }
    } else if (track->channel == 0x10) {
        const uint8_t attenuation = voice->attenuation >> 1;
        uint8_t value = 0;
        if (voice->volume >= attenuation) {
            const uint8_t level = (voice->volume - attenuation) & 0x3f;
            const uint8_t balance = mdrv->rhythm_balance;
            value = (level < balance ? 0 : level - balance) + 1;
        }
        MdrvChip_WriteTrack(mdrv, track, 0x11, value, false);
    } else if ((voice->program & 0xc0) != 0) {
        const uint8_t attenuation = voice->attenuation >> 3;
        MdrvChip_WriteTrack(
            mdrv, track, 8 + channel,
            voice->previous_volume < attenuation
                ? 0
                : voice->previous_volume - attenuation,
            false);
    }
}

// Writes the pitch of an FM voice, a rhythm portamento or an SSG voice.
static void M_Pitch(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    const MDRV_VOICE *const voice)
{
    const uint8_t channel = M_Channel(track);
    if ((track->channel & 0x80) != 0 || track->channel == 0x10) {
        MdrvChip_WriteTrack(
            mdrv, track, 0xa4 + channel, voice->pitch >> 8, false);
        MdrvChip_WriteTrack(mdrv, track, 0xa0 + channel, voice->pitch, false);
    } else if ((voice->program & 0xc0) != 0) {
        const uint16_t pitch =
            voice->octave >= 16 ? 0 : voice->pitch >> voice->octave;
        MdrvChip_WriteTrack(mdrv, track, channel * 2 + 1, pitch >> 8, false);
        MdrvChip_WriteTrack(mdrv, track, channel * 2, pitch, false);
    }
}

static void M_EnvelopeStage(
    MDRV_VOICE *const voice, const MDRV_SSG_PROGRAM *const pattern,
    const uint8_t stage)
{
    voice->envelope_stage = stage;
    voice->envelope_wait = 1;
    voice->envelope_step = stage == 0 //
        ? pattern->attack
        : stage == 1 //
            ? pattern->decay
            : stage == 2 //
                ? pattern->sustain_rate
                : pattern->release;
    voice->envelope_target = stage == 0 //
        ? 255
        : stage == 1 //
            ? pattern->sustain
            : 0;
}

static void M_Envelope(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    MDRV_VOICE *const voice)
{
    if (!voice->envelope || (voice->program & 0xc0) == 0) {
        return;
    }
    if (--voice->envelope_wait == 0) {
        voice->envelope_wait = 1;
        const int step = voice->envelope_stage == 0
            ? voice->envelope_step
            : -(int)voice->envelope_step;
        int level = voice->envelope_level + step;
        const bool reached = voice->envelope_stage == 0
            ? level >= voice->envelope_target
            : level <= voice->envelope_target;
        if (reached) {
            level = voice->envelope_target;
        }
        voice->envelope_level = level;
        const uint8_t volume =
            (uint16_t)(level * ((uint16_t)voice->volume + 1)) >> 8;
        if (volume != voice->previous_volume) {
            voice->previous_volume = volume;
            M_Volume(mdrv, track, voice);
        }
        if (reached) {
            if (level == 0 || voice->envelope_stage >= 2) {
                voice->envelope = false;
                voice->envelope_level = 0;
            } else {
                M_EnvelopeStage(
                    voice, M_Pattern(mdrv, track), voice->envelope_stage + 1);
            }
        }
    }
}

static uint8_t M_HalfDepth(const uint8_t depth)
{
    return ((depth >> 1) | (depth & 0x80)) & 0xbf;
}

static void M_Lfo(
    MDRV_VOICE *const voice, MDRV_LFO *const lfo, const bool volume)
{
    if (lfo->delay_work != 0) {
        if (--lfo->delay_work != 0) {
            return;
        }
        lfo->depth_work = M_HalfDepth(lfo->depth);
        lfo->phase = 0;
        if (volume) {
            voice->attenuation =
                lfo->ramp && (lfo->depth_work & 0x80) == 0 ? 127 : 0;
        }
    }
    const unsigned phase = lfo->phase + lfo->speed;
    lfo->phase = phase;
    if (phase < 256) {
        return;
    }
    const bool down = (lfo->depth_work & 0x80) != 0;
    if (volume) {
        voice->attenuation += down ? lfo->step : -(int)lfo->step;
    } else {
        voice->pitch += down ? -(int)lfo->step : lfo->step;
    }
    if (!lfo->ramp) {
        lfo->depth_work--;
        if ((lfo->depth_work & 0x7f) == 0) {
            lfo->depth_work =
                (uint8_t)((lfo->depth & 0x7f) + lfo->depth_work) ^ 0x80;
        }
    }
}

static void M_Tail(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    MDRV_VOICE *const voice)
{
    if ((track->channel & 0x80) != 0) {
        voice->pitch += voice->portamento;
        M_Pitch(mdrv, track, voice);
    } else if ((track->channel & 0x40) != 0) {
        if ((voice->program & 0xc0) != 0) {
            if (voice->portamento_enabled) {
                voice->pitch += voice->portamento;
            }
            M_Pitch(mdrv, track, voice);
        }
        M_Envelope(mdrv, track, voice);
    }
}

void MdrvVoice_Clock(MDRV *const mdrv, const MDRV_TRACK_STATE *const track)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    if (!track->active) {
        M_Envelope(mdrv, track, voice);
        return;
    }
    if (mdrv->fading) {
        voice->attenuation = mdrv->fade_amount;
        M_Volume(mdrv, track, voice);
    } else {
        if (voice->pitch_lfo.enabled && track->channel != 0x10) {
            M_Lfo(voice, &voice->pitch_lfo, false);
        }
        if (voice->volume_lfo.enabled) {
            M_Lfo(voice, &voice->volume_lfo, true);
            M_Volume(mdrv, track, voice);
        }
    }
    M_Tail(mdrv, track, voice);
}

static uint8_t M_Pan(const uint8_t value)
{
    const uint8_t pan = value & 3;
    return (pan == 1 ? 2 : pan == 2 ? 1 : pan) << 6;
}

static void M_Mixer(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    const MDRV_VOICE *const voice)
{
    const unsigned channel = M_Channel(track);
    const uint8_t mask = (1 << channel) | (8 << channel);
    const uint8_t mode = voice->noise_mode;
    const uint8_t bits = ((mode & 0x40) != 0 ? 1 << channel : 0)
        | ((mode & 0x80) != 0 ? 8 << channel : 0);
    if (!track->suppressed) {
        MdrvChip_WriteTrack(
            mdrv, track, 7, (mdrv->registers[7] & ~mask) | bits, false);
        if (track->effect) {
            return;
        }
    }
    mdrv->music_mixer = (mdrv->music_mixer & ~mask) | bits;
}

void MdrvVoice_SetProgram(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    const uint8_t encoded)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    const size_t number = encoded & 0x3f;
    voice->program = encoded;
    if ((track->channel & 0x80) != 0) {
        const MDRV_DECODED_SONG *const song = &mdrv->songs[mdrv->song];
        MDRV_FATAL_IF(
            number >= song->asset->fm_count, "MDRV FM program outside bank");
        const MDRV_FM_PROGRAM *const program = &song->fm[number];
        const uint8_t channel = M_Channel(track);
        for (uint8_t i = 0; i < 4; i++) {
            MdrvChip_WriteTrack(
                mdrv, track, 0x80 + i * 4 + channel, 0xff, false);
        }
        voice->mask = program->mask;
        voice->algorithm = program->algorithm;
        memcpy(voice->tl, program->tl, 4);
        for (uint8_t i = 0; i < 4; i++) {
            MdrvChip_WriteTrack(
                mdrv, track, 0x30 + i * 4 + channel, program->dt_mul[i], false);
        }
        M_Volume(mdrv, track, voice);
        const uint8_t algorithm = program->algorithm & 7;
        for (int i = 2; i >= 0; i--) {
            if ((i == 2 && algorithm < 4) || (i == 1 && algorithm < 5)
                || (i == 0 && algorithm < 7)) {
                MdrvChip_WriteTrack(
                    mdrv, track, 0x40 + i * 4 + channel, program->tl[i], false);
            }
        }
        const uint8_t *const rows[] = {
            program->ks_ar,
            program->am_dr,
            program->sr,
            program->sl_rr,
        };
        for (uint8_t row = 0; row < 4; row++) {
            for (uint8_t i = 0; i < 4; i++) {
                MdrvChip_WriteTrack(
                    mdrv, track, 0x50 + row * 16 + i * 4 + channel,
                    rows[row][i], false);
            }
        }
        MdrvChip_WriteTrack(
            mdrv, track, 0xb0 + channel, voice->algorithm, false);
        MdrvChip_WriteTrack(
            mdrv, track, 0xb4 + channel, (voice->pan & 0x3f) | 0xc0, false);
    } else if ((track->channel & 0x40) != 0) {
        voice->program ^= 0xc0;
        MDRV_FATAL_IF(
            (voice->program & 0xc0) == 0,
            "MDRV external SSG PCM is unsupported");
        const size_t count = track->effect
            ? mdrv->effects->ssg_count
            : mdrv->songs[mdrv->song].asset->ssg_count;
        MDRV_FATAL_IF(number >= count, "MDRV SSG program outside bank");
        voice->envelope_stage = 0;
        *M_Pattern(mdrv, track) = track->effect
            ? mdrv->effect_programs[number]
            : mdrv->songs[mdrv->song].ssg[number];
        voice->noise_mode = (voice->noise_mode & 0x3f) | (encoded & 0xc0);
        M_Mixer(mdrv, track, voice);
    }
}

static void M_NotePitch(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    MDRV_VOICE *const voice, const uint8_t note, const bool portamento)
{
    int key = note & 15;
    uint8_t octave = note >> 4;
    if (!portamento || (track->channel & 0x40) != 0) {
        key += voice->transpose;
        if (key < 0) {
            key += 12;
            octave--;
        } else if (key >= 12) {
            key -= 12;
            octave++;
        }
    }
    MDRV_FATAL_IF(key < 0 || key >= 12, "MDRV transposed pitch outside table");
    if ((track->channel & 0x80) != 0
        || (portamento && track->channel == 0x10)) {
        voice->pitch =
            (uint16_t)(m_FmPitch[key] + ((octave & 15) << 11) + voice->detune);
    } else if ((track->channel & 0x40) != 0) {
        MDRV_FATAL_IF(
            (voice->program & 0xc0) == 0,
            "MDRV external SSG PCM is unsupported");
        voice->pitch = m_SsgPitch[key] - voice->detune;
        voice->octave = octave;
    }
    M_Pitch(mdrv, track, voice);
}

void MdrvVoice_StartNote(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track, const uint8_t opcode,
    const uint8_t *const params, const bool legato)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    const uint8_t channel = M_Channel(track);
    const bool portamento = opcode == 0xf2;
    const uint8_t note = portamento ? params[0] : opcode;
    if (track->channel != 0x10 || portamento) {
        M_NotePitch(mdrv, track, voice, note, portamento);
    }
    if (!legato) {
        if ((track->channel & 0x80) != 0
            || (portamento && track->channel == 0x10)) {
            MdrvChip_WriteTrack(
                mdrv, track, 0x28,
                voice->mask | channel | (track->channel >= 0x83 ? 4 : 0),
                false);
            if ((voice->hardware_lfo & 8) != 0) {
                MdrvChip_WriteTrack(
                    mdrv, track, 0x22, voice->hardware_lfo & ~8, false);
                MdrvChip_WriteTrack(
                    mdrv, track, 0x22, voice->hardware_lfo | 8, false);
            }
        } else if ((track->channel & 0x40) != 0) {
            const MDRV_SSG_PROGRAM *const pattern = M_Pattern(mdrv, track);
            voice->envelope = true;
            voice->envelope_level = pattern->initial;
            M_EnvelopeStage(voice, pattern, 0);
        } else {
            MdrvChip_WriteTrack(
                mdrv, track, 0x10, voice->program & 0x3f, false);
        }
    }
    voice->pitch_lfo.delay_work = voice->pitch_lfo.delay;
    voice->volume_lfo.delay_work = voice->volume_lfo.delay;
    voice->portamento = portamento ? params[2] | ((uint16_t)params[3] << 8) : 0;
    voice->portamento_enabled = portamento;
    if (portamento && (track->channel & 0x40) == 0
        && (mdrv->songs[mdrv->song].asset->hardware & 0xff) == 0) {
        const int32_t delta = voice->portamento >= 0x8000
            ? (int32_t)voice->portamento - 65536
            : voice->portamento;
        voice->portamento = delta >= 0 ? delta / 4 : -((-delta + 3) / 4);
    }
    M_Tail(mdrv, track, voice);
}

void MdrvVoice_Rest(MDRV *const mdrv, const MDRV_TRACK_STATE *const track)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    voice->portamento = 0;
    voice->portamento_enabled = false;
    M_Tail(mdrv, track, voice);
}

void MdrvVoice_KeyOff(MDRV *const mdrv, const MDRV_TRACK_STATE *const track)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    if ((track->channel & 0x80) != 0) {
        const uint8_t channel =
            M_Channel(track) | (track->channel >= 0x83 ? 4 : 0);
        MdrvChip_WriteTrack(mdrv, track, 0x28, channel, false);
    } else if ((track->channel & 0x40) != 0) {
        if ((voice->program & 0xc0) != 0) {
            M_EnvelopeStage(voice, M_Pattern(mdrv, track), 3);
        }
    } else {
        MdrvChip_WriteTrack(
            mdrv, track, 0x10, (voice->program & 0x3f) | 0x80, false);
    }
}

void MdrvVoice_SetVolume(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track, const uint8_t opcode,
    const uint8_t *const p)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    if (track->channel == 0x10 && opcode == 0xec) {
        if ((p[0] & 0x80) == 0) {
            voice->volume = p[0];
            M_Volume(mdrv, track, voice);
            for (uint8_t i = 0; i < 6; i++) {
                mdrv->rhythm[i] = (mdrv->rhythm[i] & 0xc0) | p[i + 1];
                MdrvChip_WriteTrack(
                    mdrv, track, 0x18 + i, mdrv->rhythm[i], false);
            }
        } else {
            const uint8_t index = p[0] & 0x7f;
            MDRV_FATAL_IF(index >= 6, "MDRV rhythm level outside bank");
            mdrv->rhythm[index] = (mdrv->rhythm[index] & 0xc0) | p[1];
            MdrvChip_WriteTrack(
                mdrv, track, 0x18 + index, mdrv->rhythm[index], false);
        }
    } else {
        voice->volume = opcode == 0xf4 //
            ? voice->volume + p[0]
            : opcode == 0xf5 //
                ? voice->volume - p[0]
                : p[0];
        if ((track->channel & 0x40) == 0) {
            M_Volume(mdrv, track, voice);
        }
    }
}

void MdrvVoice_SetLfo(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track, const uint8_t opcode,
    const uint8_t *const p)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    const bool volume = opcode == 0xe8 || opcode == 0xfc;
    MDRV_LFO *const lfo = volume ? &voice->volume_lfo : &voice->pitch_lfo;
    if (p[0] == 0) {
        lfo->enabled = false;
        if (volume) {
            voice->attenuation = 0;
        }
        return;
    }
    lfo->speed = p[0];
    lfo->depth = p[1];
    lfo->ramp = opcode == 0xfb || opcode == 0xfc;
    if (lfo->ramp) {
        lfo->depth = (p[1] >> 1) | (p[1] << 7);
        if (volume) {
            lfo->depth_work = lfo->depth;
        }
    }
    lfo->step = p[2];
    if (!volume && (track->channel & 0x40) == 0
        && (mdrv->songs[mdrv->song].asset->hardware & 0xff) == 0) {
        lfo->step >>= 2;
    }
    lfo->delay = p[3] + 1;
    if (volume && lfo->ramp && lfo->delay == 0) {
        voice->attenuation = (lfo->depth & 0x80) != 0 ? 0 : 127;
        lfo->phase = 0;
    }
    lfo->enabled = true;
}

void MdrvVoice_SetHardwareLfo(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    const uint8_t *const p)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    voice->hardware_lfo = p[0];
    if ((track->channel & 0x40) != 0) {
        voice->previous_volume = p[0];
    }
    MdrvChip_WriteTrack(mdrv, track, 0x22, p[0], true);
    if (p[0] != 0) {
        voice->hardware_lfo |= (uint8_t)(p[1] << 3);
        voice->pan = (voice->pan & 0xc0) | p[2] | (uint8_t)(p[3] << 4);
        MdrvChip_WriteTrack(
            mdrv, track, 0xb4 + M_Channel(track), voice->pan, true);
    }
}

void MdrvVoice_SetDelayNoise(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track, const uint8_t value)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    if ((track->channel & 0x40) != 0) {
        voice->noise_mode = (voice->noise_mode & 0xc0) | value;
        MdrvChip_WriteTrack(mdrv, track, 6, value, false);
        if (!track->effect) {
            mdrv->music_noise = value;
        }
    } else {
        voice->pitch_lfo.delay = value + 1;
    }
}

void MdrvVoice_SetPan(
    MDRV *const mdrv, const MDRV_TRACK_STATE *const track,
    const uint8_t *const p)
{
    MDRV_VOICE *const voice = MdrvVoice_Get(mdrv, track);
    if (track->channel == 0x10) {
        MDRV_FATAL_IF(p[0] >= 6, "MDRV rhythm pan outside bank");
        mdrv->rhythm[p[0]] = (mdrv->rhythm[p[0]] & 0x3f) | M_Pan(p[1]);
        MdrvChip_WriteTrack(
            mdrv, track, 0x18 + p[0], mdrv->rhythm[p[0]], false);
    } else if ((track->channel & 0x80) != 0) {
        voice->pan = (voice->pan & 0x3f) | M_Pan(p[0]);
        MdrvChip_WriteTrack(
            mdrv, track, 0xb4 + M_Channel(track), voice->pan, false);
    }
}

void MdrvVoice_EndTrack(MDRV *const mdrv, const MDRV_TRACK_STATE *const track)
{
    MdrvVoice_Get(mdrv, track)->portamento_enabled = false;
    if (!track->effect) {
        return;
    }
    const uint8_t channel = M_Channel(track);
    const uint8_t mask = (1 << channel) | (8 << channel);
    MdrvChip_WriteTrack(
        mdrv, track, 7,
        (mdrv->registers[7] & ~mask) | (mdrv->music_mixer & mask), false);
    MdrvChip_WriteTrack(mdrv, track, 6, mdrv->music_noise, false);
    MdrvChip_WriteTrack(mdrv, track, 8 + channel, 0, false);
}
