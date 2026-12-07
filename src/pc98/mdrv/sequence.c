// Derives the driver from Regulus's MDRV2 3.4f documentation, compiled author
// examples and an analysis of TH01's driver, with command sizes from
// HertzDevil's MDT decoder. Contains no driver source or machine code.
// References: https://www.vector.co.jp/soft/dos/art/se018677.html and
// https://gist.github.com/HertzDevil/036304c692b0f26b7a9d7cfe1126a0ac

#include "pc98/mdrv/sequence.h"

#include "pc98/mdrv/chip.h"
#include "pc98/mdrv/driver.h"
#include "pc98/mdrv/voice.h"

#include <string.h>

#define M_COMMAND_BUDGET 4096

static const uint8_t m_ChannelOrder[] = { 0x80, 0x20, 0x10, 0x40 };

static void M_SetTempo(MDRV *const mdrv, const uint8_t tempo)
{
    mdrv->timer_b = tempo < 17 ? 1 : (uint8_t)-(4340 / tempo);
    MdrvChip_Write(mdrv, 0x26, mdrv->timer_b);
}

static void M_KeyOff(
    MDRV *const mdrv, MDRV_TRACK_STATE *const track, const bool voice)
{
    track->gate_remaining = 0;
    if (track->key_on) {
        track->key_on = false;
        if (voice) {
            MdrvVoice_KeyOff(mdrv, track);
        }
    }
}

static void M_ResetTrack(
    MDRV_TRACK_STATE *const track, const uint8_t channel,
    const uint32_t position)
{
    *track = (MDRV_TRACK_STATE) {
        .position = position,
        .channel = channel,
        .active = channel != 0,
        .gate = 8,
        .return_position = MDRV_NO_POSITION,
        .repeat_one_end = MDRV_NO_POSITION,
    };
}

// Assigns physical channel slots by family ordinal in directory order.
static uint8_t M_PhysicalChannel(const uint8_t source, uint8_t counts[4])
{
    for (size_t group = 0; group < sizeof(m_ChannelOrder); group++) {
        if ((source & 0xf0) == m_ChannelOrder[group]) {
            return m_ChannelOrder[group] + counts[group]++;
        }
    }
    return 0;
}

static void M_Range(
    const MDRV_SEQUENCE *const sequence, const uint32_t position,
    const uint32_t length)
{
    MDRV_FATAL_IF(
        position < sequence->commands_start
            || position >= sequence->commands_end
            || length > sequence->commands_end - position,
        "MDRV command range outside stream: %u + %u", position, length);
}

static uint16_t M_Word(const uint8_t *const bytes)
{
    return bytes[0] | ((uint16_t)bytes[1] << 8);
}

static uint32_t M_Branch(
    const MDRV_SEQUENCE *const sequence, const uint32_t base,
    const uint8_t *const displacement)
{
    const uint16_t word = M_Word(displacement);
    const int32_t relative = word >= 0x8000 ? (int32_t)word - 65536 : word;
    const int64_t target = (int64_t)base + relative;
    MDRV_FATAL_IF(
        target < sequence->commands_start || target >= sequence->commands_end,
        "MDRV branch outside stream: %lld", (long long)target);
    return (uint32_t)target;
}

static uint8_t M_ParameterCount(const uint8_t opcode, const uint8_t channel)
{
    switch (opcode) {
    case 0xe1:
    case 0xe2:
    case 0xe3:
    case 0xe5:
    case 0xfe:
    case 0xff:
        return 0;
    case 0xe8:
    case 0xed:
    case 0xf2:
    case 0xfb:
    case 0xfc:
    case 0xfd:
        return 4;
    case 0xee:
    case 0xf3:
    case 0xf9:
    case 0xfa:
        return 2;
    case 0xf6:
    case 0xf7:
        return 3;
    case 0xf1:
        return channel == 0x10 ? 2 : 1;
    default:
        return 1;
    }
}

static bool M_IsNote(const uint8_t opcode)
{
    return opcode <= 0x8b && (opcode & 15) <= 11;
}

// Plays a note (00..8B), rest (90) or portamento (F2), merging same-pitch
// ties (91). A tie to a different pitch makes the next note legato and keeps
// this one from keying off at its gate.
static void M_Duration(
    MDRV *const mdrv, MDRV_SEQUENCE *const sequence,
    MDRV_TRACK_STATE *const track, const uint8_t opcode,
    const uint8_t *const params, uint32_t *const budget)
{
    uint32_t duration = params[opcode == 0xf2 ? 1 : 0];
    bool slur = false;
    if (opcode != 0xf2 && opcode != 0x90) {
        while (track->position < sequence->commands_end
               && sequence->work[track->position] == 0x91) {
            MDRV_FATAL_IF(*budget == 0, "MDRV tie chain exceeds pulse budget");
            (*budget)--;
            M_Range(sequence, track->position, 2);
            track->position++;
            if (sequence->work[track->position] != opcode) {
                slur = true;
                break;
            }
            M_Range(sequence, track->position, 2);
            duration += sequence->work[track->position + 1];
            MDRV_FATAL_IF(
                duration > UINT16_MAX, "MDRV tied duration exceeds work range");
            track->position += 2;
        }
    } else if (
        track->position < sequence->commands_end
        && sequence->work[track->position] == 0x91) {
        track->position++;
        slur = true;
    }
    const bool legato = track->legato;
    track->legato = slur;
    track->remaining = duration;
    track->gate_remaining = 0;
    if (opcode == 0x90) {
        MdrvVoice_Rest(mdrv, track);
        return;
    }
    track->key_on = true;
    const uint32_t gate =
        opcode == 0xf2 ? duration : duration * track->gate / 8;
    MdrvVoice_StartNote(mdrv, track, opcode, params, legato);
    if (!slur && gate != 0) {
        track->gate_remaining = gate - 1;
        if (track->gate_remaining == 0) {
            M_KeyOff(mdrv, track, true);
        }
    }
}

static void M_Command(
    MDRV *const mdrv, MDRV_SEQUENCE *const sequence,
    MDRV_TRACK_STATE *const track, const uint32_t offset, const uint8_t opcode,
    const uint8_t *const params)
{
    uint32_t target = 0;
    switch (opcode) {
    case 0xe0:
        MDRV_FATAL_IF(track->repeat_one, "Nested MDRV E0 repeat");
        track->repeat_one = true;
        track->repeat_one_start = track->position;
        track->repeat_one_end = MDRV_NO_POSITION;
        track->repeat_one_count = params[0];
        break;
    case 0xe1:
        MDRV_FATAL_IF(!track->repeat_one, "MDRV E1 without E0");
        if (track->repeat_one_count == 1) {
            MDRV_FATAL_IF(
                track->repeat_one_end == MDRV_NO_POSITION,
                "MDRV E1 has no repeat end");
            track->position = track->repeat_one_end;
            track->repeat_one = false;
        }
        break;
    case 0xe2:
        MDRV_FATAL_IF(!track->repeat_one, "MDRV E2 without E0");
        track->repeat_one_count--;
        if (track->repeat_one_count != 0) {
            track->repeat_one_end = track->position;
            track->position = track->repeat_one_start;
        } else {
            track->repeat_one = false;
        }
        break;
    case 0xe3:
        track->key_on = false;
        track->gate_remaining = 0;
        MdrvVoice_KeyOff(mdrv, track);
        break;
    case 0xe4:
        MDRV_FATAL_IF(track->repeat_two, "Nested MDRV E4 repeat");
        track->repeat_two = true;
        track->repeat_two_start = track->position;
        track->repeat_two_count = params[0];
        break;
    case 0xe5:
        MDRV_FATAL_IF(!track->repeat_two, "MDRV E5 without E4");
        if (track->repeat_two_count == 0 || --track->repeat_two_count != 0) {
            track->position = track->repeat_two_start;
        } else {
            track->repeat_two = false;
        }
        break;
    case 0xe6:
        MdrvVoice_Get(mdrv, track)->detune = (int8_t)params[0];
        break;
    case 0xe7:
        MdrvVoice_Get(mdrv, track)->transpose = (int8_t)params[0];
        break;
    case 0xe8:
    case 0xed:
    case 0xfb:
    case 0xfc:
        MdrvVoice_SetLfo(mdrv, track, opcode, params);
        break;
    case 0xe9:
        M_SetTempo(mdrv, params[0]);
        break;
    case 0xea:
        MDRV_FATAL_IF(params[0] > 8, "Invalid MDRV gate");
        track->gate = params[0];
        break;
    case 0xeb:
        MdrvVoice_SetProgram(mdrv, track, params[0]);
        break;
    case 0xec:
    case 0xf4:
    case 0xf5:
        MdrvVoice_SetVolume(mdrv, track, opcode, params);
        break;
    case 0xee:
        MdrvChip_Output(mdrv, track, params[0], params[1], true);
        break;
    case 0xef:
        MdrvVoice_SetDelayNoise(mdrv, track, params[0]);
        break;
    case 0xf0:
        Mdrv_Fade(mdrv, params[0]);
        break;
    case 0xf1:
        MdrvVoice_SetPan(mdrv, track, params);
        break;
    case 0xf3:
        track->position = M_Branch(sequence, offset + 2, params);
        break;
    case 0xf6:
        target = M_Branch(sequence, track->position, params + 1);
        sequence->work[target] = params[0];
        break;
    case 0xf7:
        target = offset + 1;
        if (sequence->work[target] != 0) {
            sequence->work[target]--;
            if (sequence->work[target] == 0) {
                break;
            }
        }
        track->position = M_Branch(sequence, offset + 3, params + 1);
        break;
    case 0xf8:
        break;
    case 0xf9:
        target = M_Branch(sequence, track->position, params);
        if (sequence->work[target] == 1) {
            M_Range(sequence, target, 3);
            track->position = target + 3;
        }
        break;
    case 0xfa:
        MDRV_FATAL_IF(
            sequence->music == nullptr, "MDRV effect calls music pattern");
        MDRV_FATAL_IF(
            track->return_position != MDRV_NO_POSITION,
            "Nested MDRV user track");
        target = M_Word(params);
        M_Range(sequence, target, 1);
        track->return_position = track->position;
        track->position = target;
        break;
    case 0xfd:
        MdrvVoice_SetHardwareLfo(mdrv, track, params);
        break;
    case 0xfe:
        break;
    case 0xff:
        if (track->return_position != MDRV_NO_POSITION) {
            track->position = track->return_position;
            track->return_position = MDRV_NO_POSITION;
            break;
        }
        if (sequence->music == nullptr) {
            track->key_on = false;
            track->gate_remaining = 0;
            sequence->effect_counter--;
        }
        track->active = false;
        MdrvVoice_EndTrack(mdrv, track);
        break;
    default:
        LOG_FATAL("Unsupported MDRV opcode %02x at %u", opcode, offset);
    }
}

// Runs one clock of a track: its voice's periodic work, the gate countdown,
// and the commands up to the next note or rest.
static void M_Advance(
    MDRV *const mdrv, MDRV_SEQUENCE *const sequence,
    MDRV_TRACK_STATE *const track)
{
    MdrvVoice_Clock(mdrv, track);
    if (!track->active) {
        return;
    }
    if (track->gate_remaining != 0 && --track->gate_remaining == 0) {
        M_KeyOff(mdrv, track, true);
    }
    if (track->remaining != 0 && --track->remaining != 0) {
        return;
    }
    uint32_t budget = M_COMMAND_BUDGET;
    while (track->active && track->remaining == 0) {
        MDRV_FATAL_IF(budget == 0, "MDRV track exceeds pulse budget");
        budget--;
        const uint32_t offset = track->position;
        M_Range(sequence, offset, 1);
        const uint8_t opcode = sequence->work[offset];
        MDRV_FATAL_IF(
            !M_IsNote(opcode) && opcode != 0x90 && opcode < 0xe0,
            "Invalid MDRV opcode %02x at %u", opcode, offset);
        uint8_t count =
            opcode < 0xe0 ? 1 : M_ParameterCount(opcode, track->channel);
        M_Range(sequence, offset, (uint32_t)count + 1);
        const uint8_t *const params = sequence->work + offset + 1;
        if (opcode == 0xec && track->channel == 0x10) {
            count = (params[0] & 0x80) != 0 ? 2 : 7;
            M_Range(sequence, offset, (uint32_t)count + 1);
        }
        // Copy parameters before a shared repeat counter can change them.
        uint8_t copy[7];
        memcpy(copy, params, count);
        track->position += (uint32_t)count + 1;
        if (opcode < 0xe0 || opcode == 0xf2) {
            MDRV_FATAL_IF(
                opcode == 0xf2 && !M_IsNote(copy[0]),
                "Invalid MDRV portamento pitch");
            M_Duration(mdrv, sequence, track, opcode, copy, &budget);
        } else {
            M_Command(mdrv, sequence, track, offset, opcode, copy);
        }
    }
}

static void M_Mask(
    MDRV_SEQUENCE *const music, const uint8_t channel, const bool suppressed,
    const bool active_only)
{
    for (uint16_t i = 0; i < music->track_count; i++) {
        MDRV_TRACK_STATE *const track = &music->tracks[i];
        if (track->channel == channel && (!active_only || track->active)) {
            track->suppressed = suppressed;
        }
    }
}

// Visits music tracks in directory order and effect tracks from the last
// slot down.
static MDRV_TRACK_STATE *M_Track(
    MDRV_SEQUENCE *const sequence, const uint16_t ordinal)
{
    const int32_t index = sequence->music != nullptr
        ? ordinal
        : sequence->track_count - 1 - ordinal;
    return &sequence->tracks[index];
}

// Clocks the tracks whose channel masked by mask equals group. Music SSG
// tracks keep their envelope clock after they end.
static void M_AdvanceGroup(
    MDRV *const mdrv, MDRV_SEQUENCE *const sequence, const uint8_t group,
    const uint8_t mask, const bool idle_ssg)
{
    if (!sequence->playing && !idle_ssg) {
        return;
    }
    for (uint16_t ordinal = 0; ordinal < sequence->track_count; ordinal++) {
        MDRV_TRACK_STATE *const track = M_Track(sequence, ordinal);
        const bool clock = track->active
            || (sequence->music != nullptr && (track->channel & 0xf0) == 0x40);
        if (clock && (track->channel & mask) == group) {
            M_Advance(mdrv, sequence, track);
        }
    }
}

static bool M_AnyActive(const MDRV_SEQUENCE *const sequence)
{
    for (uint16_t i = 0; i < sequence->track_count; i++) {
        if (sequence->tracks[i].active) {
            return true;
        }
    }
    return false;
}

static bool M_MusicFinished(const MDRV_SEQUENCE *const music)
{
    return music->playing && !M_AnyActive(music);
}

void MdrvSequence_Stop(
    MDRV *const mdrv, MDRV_SEQUENCE *const sequence, const bool voice)
{
    if (!sequence->playing) {
        return;
    }
    for (size_t group = 0; group < sizeof(m_ChannelOrder); group++) {
        for (uint16_t ordinal = 0; ordinal < sequence->track_count; ordinal++) {
            MDRV_TRACK_STATE *const track = M_Track(sequence, ordinal);
            if ((track->channel & 0xf0) == m_ChannelOrder[group]) {
                M_KeyOff(mdrv, track, voice);
                track->active = false;
                track->remaining = 0;
                track->legato = false;
            }
        }
    }
    sequence->playing = false;
}

static void M_ResetMusicTracks(MDRV_SEQUENCE *const music, const bool active)
{
    uint8_t counts[4] = {};
    for (uint16_t i = 0; i < music->track_count; i++) {
        const MDRV_TRACK *const source = &music->music->tracks[i];
        M_ResetTrack(
            &music->tracks[i], M_PhysicalChannel(source->channel, counts),
            source->offset);
        music->tracks[i].active &= active;
    }
}

// Ends the song after its last track, or restarts it when header flag 80
// requests repeat. Both cancel the effects and reset the controls, keeping
// volumes and programs; only the end silences the chip.
static void M_CompleteMusic(MDRV *const mdrv)
{
    MDRV_SEQUENCE *const music = &mdrv->music_sequence;
    const bool restart = (music->music->flags & 0x80) != 0;
    M_ResetMusicTracks(music, restart);
    music->playing = restart;
    mdrv->effect_sequence.playing = false;
    MdrvVoice_ResetControls(mdrv);
    if (!restart) {
        MdrvChip_Silence(mdrv);
        MdrvChip_Setup(mdrv);
        MdrvChip_Silence(mdrv);
    }
}

static void M_Finish(MDRV *const mdrv, MDRV_SEQUENCE *const sequence)
{
    if (sequence->playing && !M_AnyActive(sequence)) {
        MdrvSequence_Stop(mdrv, sequence, true);
    }
}

void MdrvSequence_Tick(MDRV *const mdrv)
{
    MDRV_SEQUENCE *const music = &mdrv->music_sequence;
    MDRV_SEQUENCE *const effects = &mdrv->effect_sequence;
    for (size_t group = 0; group < 3; group++) {
        M_AdvanceGroup(mdrv, music, m_ChannelOrder[group], 0xf0, false);
        if (M_MusicFinished(music)) {
            M_CompleteMusic(mdrv);
            return;
        }
    }
    for (uint8_t channel = 0x40; channel <= 0x42; channel++) {
        bool owned = false;
        for (uint16_t i = 0; i < effects->track_count; i++) {
            owned |= effects->tracks[i].active
                && effects->tracks[i].channel == channel;
        }
        M_Mask(music, channel, owned, false);
        M_AdvanceGroup(mdrv, effects, channel, 0xff, false);
        // The driver's wrapping effect count, not the live tracks, releases
        // the music.
        if (effects->effect_counter == 0) {
            M_Mask(music, channel, false, true);
        }
        M_AdvanceGroup(mdrv, music, channel, 0xff, effects->playing);
        if (M_MusicFinished(music)) {
            M_CompleteMusic(mdrv);
            return;
        }
    }
    M_Finish(mdrv, music);
    M_Finish(mdrv, effects);
}

RESULT MdrvSequence_Validate(const MDRV_MUSIC *const song)
{
    FAIL_IF(
        song->size > 65536 || song->track_count == 0,
        "Invalid MDRV song workspace");
    uint8_t counts[4] = {};
    for (uint16_t i = 0; i < song->track_count; i++) {
        FAIL_IF(
            (song->tracks[i].channel & 0x20) != 0,
            "MDRV external PCM tracks are unsupported");
        M_PhysicalChannel(song->tracks[i].channel, counts);
        FAIL_IF(
            counts[0] > 6 || counts[2] > 1 || counts[3] > 3,
            "MDRV song exceeds physical channel slots");
    }
    return OK;
}

void MdrvSequence_Create(
    MDRV_SEQUENCE *const sequence, const size_t size, const uint16_t capacity,
    const ALLOCATOR *const allocator)
{
    *sequence = (MDRV_SEQUENCE) {
        .work_size = size,
        .capacity = capacity,
    };
    const size_t tracks_size = capacity * sizeof(*sequence->tracks);
    uint8_t *const block = Allocator_AllocZ(allocator, tracks_size + size);
    sequence->tracks = (MDRV_TRACK_STATE *)block;
    sequence->work = block + tracks_size;
}

void MdrvSequence_Load(MDRV_SEQUENCE *const music, const MDRV_MUSIC *const song)
{
    music->music = song;
    music->work_size = song->size;
    music->commands_start = song->commands_offset;
    music->commands_end = song->fm_offset;
    memcpy(music->work, song->bytes, song->size);
    memset(music->tracks, 0, music->capacity * sizeof(*music->tracks));
    music->playing = true;
    music->track_count = song->track_count;
    M_ResetMusicTracks(music, true);
}

void MdrvSequence_StartEffect(
    MDRV_SEQUENCE *const sequence, const MDRV_EFFECT *const effect)
{
    sequence->playing = true;
    sequence->effect_counter = effect->channel_count;
    if (sequence->track_count < effect->channel_count) {
        sequence->track_count = effect->channel_count;
    }
    for (uint16_t i = 0; i < effect->channel_count; i++) {
        MDRV_TRACK_STATE *const track = &sequence->tracks[i];
        track->position = effect->stream_offsets[i];
        track->remaining = 0;
        track->gate_remaining = 0;
        track->active = true;
        track->effect = true;
        track->repeat_one = false;
        track->repeat_two = false;
        track->repeat_one_end = MDRV_NO_POSITION;
        track->return_position = MDRV_NO_POSITION;
    }
}
