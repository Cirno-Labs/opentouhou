#include "midi/sf2/synth.h"

#include "core/base/utils.h"
#include "midi/sf2/effects.h"
#include "midi/sf2/voice.h"

#include <string.h>

#define M_CHANNEL_COUNT 16
#define M_VOICE_COUNT 256
#define M_BLOCK_FRAMES 64
#define M_DRUM_CHANNEL 9
#define M_DRUM_BANK 128
#define M_NO_PARAMETER 0x3fff

// Is the shortest a note plays, in frames per second of sample rate: 10 ms,
// as in FluidSynth. Songs end drum notes a tick after they start.
#define M_MIN_NOTE_DIVISOR 100

// Is the gain of the mix. It matches FluidSynth's default level and keeps
// the games' songs on GeneralUser GS under full scale.
#define M_MIX_GAIN 0.25f

typedef enum {
    M_MODE_GM,
    M_MODE_GS,
    M_MODE_XG,
} M_MODE;

typedef struct {
    MIDI_SF2_CHANNEL_STATE state;
    const MIDI_SF2_PRESET *preset;
    uint8_t program;
    bool drums;
    // Is the RPN or NRPN that data entry changes, with its MSB in bits 7
    // to 13.
    uint16_t parameter;
    bool is_nrpn;
    // Holds the data entry of each RPN from 0 to 2, MSB and LSB.
    uint8_t rpn_data[3][2];
} M_CHANNEL;

typedef struct {
    MIDI_SF2_VOICE voice;
    uint8_t channel;
    uint8_t key;
    int32_t exclusive_class;
    // Counts note-ons, to find the oldest voice.
    uint32_t age;
    // Counts the frames the voice has played, up to the shortest note.
    uint32_t frames;
    bool key_down;
    // Is held by the sostenuto pedal.
    bool sostenuto;
} M_SLOT;

struct MIDI_SF2_SYNTH {
    const ALLOCATOR *allocator;
    const MIDI_SF2_BANK *bank;
    const int16_t *data;
    uint32_t sample_rate;
    M_MODE mode;
    float master_volume;
    uint32_t age;
    MIDI_SF2_EFFECTS *effects;
    M_CHANNEL channels[M_CHANNEL_COUNT];
    M_SLOT slots[M_VOICE_COUNT];
};

static bool M_IsPlaying(const M_SLOT *const slot)
{
    return MidiSf2Voice_IsPlaying(&slot->voice);
}

// Finds the preset of a channel for its bank and program. A missing
// melodic variation falls back to bank 0, a missing drum kit to kit 0.
static void M_SelectPreset(
    MIDI_SF2_SYNTH *const synth, M_CHANNEL *const channel)
{
    const uint8_t program = channel->program;
    if (channel->drums) {
        channel->preset =
            MidiSf2Bank_FindPreset(synth->bank, M_DRUM_BANK, program);
        if (channel->preset == nullptr) {
            channel->preset =
                MidiSf2Bank_FindPreset(synth->bank, M_DRUM_BANK, 0);
        }
        return;
    }
    const uint8_t msb = channel->state.controllers[0];
    const uint16_t bank = synth->mode == M_MODE_GS ? msb : 0;
    channel->preset = MidiSf2Bank_FindPreset(synth->bank, bank, program);
    if (channel->preset == nullptr) {
        channel->preset = MidiSf2Bank_FindPreset(synth->bank, 0, program);
    }
}

// Sets the controllers that Reset All Controllers resets, after GM2.
static void M_ResetControllers(M_CHANNEL *const channel)
{
    MIDI_SF2_CHANNEL_STATE *const state = &channel->state;
    state->controllers[1] = 0;
    state->controllers[11] = 127;
    state->controllers[64] = 0;
    state->controllers[65] = 0;
    state->controllers[66] = 0;
    state->controllers[67] = 0;
    state->channel_pressure = 0;
    state->pitch_wheel = 8192;
    channel->parameter = M_NO_PARAMETER;
}

static void M_ResetChannel(
    MIDI_SF2_SYNTH *const synth, M_CHANNEL *const channel, const int index)
{
    memset(channel, 0, sizeof(*channel));
    MIDI_SF2_CHANNEL_STATE *const state = &channel->state;
    state->controllers[7] = 100;
    state->controllers[10] = 64;
    state->controllers[91] = 40;
    state->pitch_wheel_range = 2.0f;
    channel->rpn_data[0][0] = 2;
    channel->rpn_data[1][0] = 64;
    channel->rpn_data[2][0] = 64;
    M_ResetControllers(channel);
    channel->drums = index == M_DRUM_CHANNEL;
    M_SelectPreset(synth, channel);
}

static void M_UpdateChannel(MIDI_SF2_SYNTH *const synth, const int channel)
{
    for (int i = 0; i < M_VOICE_COUNT; i++) {
        M_SLOT *const slot = &synth->slots[i];
        if (slot->channel == channel && M_IsPlaying(slot)) {
            MidiSf2Voice_Update(&slot->voice);
        }
    }
}

// Releases a voice whose key is up, unless a pedal holds it. A voice
// younger than the shortest note is released by MidiSf2Synth_Render once it
// is old enough.
static void M_ReleaseIfFree(MIDI_SF2_SYNTH *const synth, M_SLOT *const slot)
{
    const uint8_t *const controllers =
        synth->channels[slot->channel].state.controllers;
    const uint32_t shortest = synth->sample_rate / M_MIN_NOTE_DIVISOR;
    if (!slot->key_down && controllers[64] < 64 && !slot->sostenuto
        && slot->frames >= shortest) {
        MidiSf2Voice_Release(&slot->voice);
    }
}

static void M_ReleaseChannel(MIDI_SF2_SYNTH *const synth, const int channel)
{
    for (int i = 0; i < M_VOICE_COUNT; i++) {
        M_SLOT *const slot = &synth->slots[i];
        if (slot->channel == channel && M_IsPlaying(slot)) {
            slot->key_down = false;
            M_ReleaseIfFree(synth, slot);
        }
    }
}

static void M_NoteOff(
    MIDI_SF2_SYNTH *const synth, const int channel, const int key)
{
    for (int i = 0; i < M_VOICE_COUNT; i++) {
        M_SLOT *const slot = &synth->slots[i];
        if (slot->channel == channel && slot->key == key && slot->key_down
            && M_IsPlaying(slot)) {
            slot->key_down = false;
            M_ReleaseIfFree(synth, slot);
        }
    }
}

// Returns a free slot, or steals the one that matters least: a released
// voice before a held one, then the quietest, then the oldest.
static M_SLOT *M_FindSlot(MIDI_SF2_SYNTH *const synth)
{
    M_SLOT *best = nullptr;
    float best_score = 0.0f;
    for (int i = 0; i < M_VOICE_COUNT; i++) {
        M_SLOT *const slot = &synth->slots[i];
        if (!M_IsPlaying(slot)) {
            return slot;
        }
        float score = MidiSf2Voice_GetGain(&slot->voice);
        if (slot->voice.released) {
            score *= 0.1f;
        }
        const bool older =
            best != nullptr && score == best_score && slot->age < best->age;
        if (best == nullptr || score < best_score || older) {
            best = slot;
            best_score = score;
        }
    }
    return best;
}

static void M_NoteOn(
    MIDI_SF2_SYNTH *const synth, const int index, const int key,
    const int velocity)
{
    M_CHANNEL *const channel = &synth->channels[index];
    if (channel->preset == nullptr) {
        return;
    }
    // A repeated key ends the note it repeats.
    M_NoteOff(synth, index, key);
    const uint32_t age = ++synth->age;
    size_t count = 0;
    const MIDI_SF2_REGION *const regions =
        MidiSf2Bank_GetRegions(channel->preset, &count);
    for (size_t i = 0; i < count; i++) {
        const MIDI_SF2_REGION *const region = &regions[i];
        const bool key_in = key >= region->key_low && key <= region->key_high;
        const bool velocity_in = velocity >= region->velocity_low
            && velocity <= region->velocity_high;
        if (!key_in || !velocity_in) {
            continue;
        }
        // A region with an exclusive class cuts the channel's other notes
        // of that class.
        const int32_t exclusive =
            region->generators[MIDI_SF2_GEN_EXCLUSIVE_CLASS];
        for (int j = 0; j < M_VOICE_COUNT && exclusive != 0; j++) {
            M_SLOT *const other = &synth->slots[j];
            const bool same_class = other->channel == index
                && other->exclusive_class == exclusive && other->age != age;
            if (same_class && M_IsPlaying(other)) {
                MidiSf2Voice_Stop(&other->voice);
            }
        }
        M_SLOT *const slot = M_FindSlot(synth);
        MidiSf2Voice_Start(
            &slot->voice, region, synth->data, &channel->state, (uint8_t)key,
            (uint8_t)velocity, synth->sample_rate);
        slot->channel = (uint8_t)index;
        slot->key = (uint8_t)key;
        slot->exclusive_class = exclusive;
        slot->age = age;
        slot->frames = 0;
        slot->key_down = true;
        slot->sostenuto = false;
    }
}

// Applies the data entry of an RPN to the channel.
static void M_ApplyRpn(M_CHANNEL *const channel, const int rpn)
{
    MIDI_SF2_CHANNEL_STATE *const state = &channel->state;
    const uint8_t *const data = channel->rpn_data[rpn];
    if (rpn == 0) {
        state->pitch_wheel_range = data[0] + data[1] / 100.0f;
    } else if (rpn == 1) {
        const int value = (data[0] << 7 | data[1]) - 8192;
        state->offsets[MIDI_SF2_GEN_FINE_TUNE] = value * 100 / 8192;
    } else {
        state->offsets[MIDI_SF2_GEN_COARSE_TUNE] = data[0] - 64;
    }
}

// Applies a GS NRPN, the MSB of its data less 64, to the channel's
// generator offsets. The scales are approximations of the SC-55's.
static void M_ApplyNrpn(M_CHANNEL *const channel, const int value)
{
    static const struct {
        uint16_t nrpn;
        MIDI_SF2_GENERATOR generator;
        int32_t scale;
    } table[] = {
        { 0x0088, MIDI_SF2_GEN_FREQ_VIB_LFO, 20 },
        { 0x0089, MIDI_SF2_GEN_VIB_LFO_TO_PITCH, 4 },
        { 0x008a, MIDI_SF2_GEN_DELAY_VIB_LFO, 40 },
        { 0x00a0, MIDI_SF2_GEN_INITIAL_FILTER_FC, 60 },
        { 0x00a1, MIDI_SF2_GEN_INITIAL_FILTER_Q, 3 },
        { 0x00e3, MIDI_SF2_GEN_ATTACK_VOL_ENV, 60 },
        { 0x00e4, MIDI_SF2_GEN_DECAY_VOL_ENV, 60 },
        { 0x00e6, MIDI_SF2_GEN_RELEASE_VOL_ENV, 60 },
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (table[i].nrpn == channel->parameter) {
            channel->state.offsets[table[i].generator] = value * table[i].scale;
        }
    }
}

static void M_DataEntry(
    M_CHANNEL *const channel, const int byte, const uint8_t value)
{
    if (channel->parameter == M_NO_PARAMETER) {
        return;
    }
    if (channel->is_nrpn) {
        if (byte == 0) {
            M_ApplyNrpn(channel, value - 64);
        }
        return;
    }
    if (channel->parameter <= 2) {
        channel->rpn_data[channel->parameter][byte] = value;
        M_ApplyRpn(channel, channel->parameter);
    }
}

static void M_Controller(
    MIDI_SF2_SYNTH *const synth, const int index, const int number,
    const uint8_t value)
{
    M_CHANNEL *const channel = &synth->channels[index];
    uint8_t *const controllers = channel->state.controllers;
    const uint8_t previous = controllers[number];
    if (number < 120) {
        controllers[number] = value;
    }
    switch (number) {
    case 6:
        M_DataEntry(channel, 0, value);
        break;
    case 38:
        M_DataEntry(channel, 1, value);
        break;
    case 64:
        if (value < 64) {
            for (int i = 0; i < M_VOICE_COUNT; i++) {
                M_SLOT *const slot = &synth->slots[i];
                if (slot->channel == index && M_IsPlaying(slot)) {
                    M_ReleaseIfFree(synth, slot);
                }
            }
        }
        break;
    case 66:
        for (int i = 0; i < M_VOICE_COUNT; i++) {
            M_SLOT *const slot = &synth->slots[i];
            if (slot->channel != index || !M_IsPlaying(slot)) {
                continue;
            }
            if (value >= 64 && previous < 64) {
                slot->sostenuto = slot->key_down;
            } else if (value < 64) {
                slot->sostenuto = false;
                M_ReleaseIfFree(synth, slot);
            }
        }
        break;
    case 96:
    case 97:
        if (!channel->is_nrpn && channel->parameter <= 2) {
            const uint8_t msb = channel->rpn_data[channel->parameter][0];
            const int step = number == 96 ? 1 : -1;
            M_DataEntry(channel, 0, (uint8_t)CLAMP(msb + step, 0, 127));
        }
        break;
    case 98:
    case 99:
        channel->is_nrpn = true;
        channel->parameter = (uint16_t)(controllers[99] << 7 | controllers[98]);
        break;
    case 100:
    case 101:
        channel->is_nrpn = false;
        channel->parameter =
            (uint16_t)(controllers[101] << 7 | controllers[100]);
        break;
    case 120:
        for (int i = 0; i < M_VOICE_COUNT; i++) {
            M_SLOT *const slot = &synth->slots[i];
            if (slot->channel == index && M_IsPlaying(slot)) {
                MidiSf2Voice_Stop(&slot->voice);
            }
        }
        break;
    case 121:
        M_ResetControllers(channel);
        M_ReleaseChannel(synth, index);
        break;
    case 123:
    case 124:
    case 125:
    case 126:
    case 127:
        M_ReleaseChannel(synth, index);
        break;
    default:
        break;
    }
    M_UpdateChannel(synth, index);
}

// Resets every channel, for a GM, GS or XG reset message.
static void M_ResetAll(MIDI_SF2_SYNTH *const synth, const M_MODE mode)
{
    for (int i = 0; i < M_VOICE_COUNT; i++) {
        M_SLOT *const slot = &synth->slots[i];
        if (M_IsPlaying(slot)) {
            MidiSf2Voice_Stop(&slot->voice);
        }
    }
    synth->mode = mode;
    synth->master_volume = 1.0f;
    for (int i = 0; i < M_CHANNEL_COUNT; i++) {
        M_ResetChannel(synth, &synth->channels[i], i);
    }
    MidiSf2Effects_SetReverbType(synth->effects, MIDI_SF2_REVERB_HALL_2);
    MidiSf2Effects_SetChorusType(synth->effects, MIDI_SF2_CHORUS_3);
}

// Returns the channel of a GS part block, the low nibble of 0x1n. Part 10
// comes first, as block 0.
static int M_GetGsChannel(const uint8_t block)
{
    const int part = block & 0x0f;
    if (part == 0) {
        return M_DRUM_CHANNEL;
    }
    return part <= 9 ? part - 1 : part;
}

// Applies a GS data set (DT1) to address, one byte of data.
static void M_GsDataSet(
    MIDI_SF2_SYNTH *const synth, const uint8_t *const address,
    const uint8_t value)
{
    if (address[0] != 0x40) {
        return;
    }
    if (address[1] == 0x00 && address[2] == 0x7f) {
        M_ResetAll(synth, M_MODE_GS);
    } else if (address[1] == 0x00 && address[2] == 0x04) {
        synth->master_volume = MIN(value, 127) / 127.0f;
    } else if (address[1] == 0x01 && address[2] == 0x30) {
        MidiSf2Effects_SetReverbType(synth->effects, MIN(value, 7));
    } else if (address[1] == 0x01 && address[2] == 0x38) {
        MidiSf2Effects_SetChorusType(synth->effects, MIN(value, 7));
    } else if ((address[1] & 0xf0) == 0x10) {
        const int index = M_GetGsChannel(address[1]);
        M_CHANNEL *const channel = &synth->channels[index];
        switch (address[2]) {
        case 0x15:
            channel->drums = value != 0;
            M_SelectPreset(synth, channel);
            break;
        case 0x19:
            M_Controller(synth, index, 7, value);
            break;
        case 0x1c:
            // Pan 0 is random in GS; it plays centred here.
            M_Controller(synth, index, 10, value == 0 ? 64 : value);
            break;
        case 0x21:
            M_Controller(synth, index, 93, value);
            break;
        case 0x22:
            M_Controller(synth, index, 91, value);
            break;
        default:
            break;
        }
    }
}

static void M_SysEx(
    MIDI_SF2_SYNTH *const synth, const uint8_t *const data, const uint32_t size)
{
    // Universal non-real-time: GM system on and off, GM2 on.
    if (size >= 5 && data[1] == 0x7e && data[3] == 0x09) {
        M_ResetAll(synth, data[4] == 0x01 ? M_MODE_GM : M_MODE_GS);
        return;
    }
    // Universal real-time master volume, 14 bits.
    if (size >= 7 && data[1] == 0x7f && data[3] == 0x04 && data[4] == 0x01) {
        synth->master_volume = (data[5] | data[6] << 7) / 16383.0f;
        return;
    }
    // Roland GS data set: 41 dev 42 12, a 3-byte address, then data.
    const bool roland =
        size >= 10 && data[1] == 0x41 && data[3] == 0x42 && data[4] == 0x12;
    if (roland) {
        M_GsDataSet(synth, &data[5], data[8]);
        return;
    }
    // Yamaha XG system on: 43 1n 4C 00 00 7E 00.
    const bool xg = size >= 8 && data[1] == 0x43 && (data[2] & 0xf0) == 0x10
        && data[3] == 0x4c && data[6] == 0x7e;
    if (xg) {
        M_ResetAll(synth, M_MODE_XG);
    }
}

RESULT MidiSf2Synth_Create(
    const MIDI_SF2_BANK *const bank, const uint32_t sample_rate,
    const ALLOCATOR *const allocator, MIDI_SF2_SYNTH **const out)
{
    *out = nullptr;
    FAIL_IF(
        MidiSf2Bank_FindPreset(bank, 0, 0) == nullptr,
        "SoundFont has no preset 0 in bank 0");
    MIDI_SF2_EFFECTS *effects = nullptr;
    MUST(MidiSf2Effects_Create(sample_rate, allocator, &effects));
    MIDI_SF2_SYNTH *const synth = Allocator_AllocZ(allocator, sizeof(*synth));
    synth->allocator = allocator;
    synth->bank = bank;
    size_t count = 0;
    synth->data = MidiSf2Bank_GetSampleData(bank, &count);
    synth->sample_rate = sample_rate;
    synth->effects = effects;
    M_ResetAll(synth, M_MODE_GS);
    *out = synth;
    return OK;
}

void MidiSf2Synth_Send(
    MIDI_SF2_SYNTH *const synth, const uint8_t *const data, const uint32_t size)
{
    if (size == 0) {
        return;
    }
    if (data[0] == 0xf0) {
        M_SysEx(synth, data, size);
        return;
    }
    const int status = data[0] & 0xf0;
    const int index = data[0] & 0x0f;
    const uint8_t first = size > 1 ? data[1] & 0x7f : 0;
    const uint8_t second = size > 2 ? data[2] & 0x7f : 0;
    M_CHANNEL *const channel = &synth->channels[index];
    switch (status) {
    case 0x80:
        M_NoteOff(synth, index, first);
        break;
    case 0x90:
        if (second == 0) {
            M_NoteOff(synth, index, first);
        } else {
            M_NoteOn(synth, index, first, second);
        }
        break;
    case 0xb0:
        M_Controller(synth, index, first, second);
        break;
    case 0xc0:
        channel->program = first;
        M_SelectPreset(synth, channel);
        break;
    case 0xd0:
        channel->state.channel_pressure = first;
        M_UpdateChannel(synth, index);
        break;
    case 0xe0:
        channel->state.pitch_wheel = (uint16_t)(first | second << 7);
        M_UpdateChannel(synth, index);
        break;
    default:
        break;
    }
}

void MidiSf2Synth_Render(
    MIDI_SF2_SYNTH *const synth, float *const out, size_t frames)
{
    float dry[M_BLOCK_FRAMES * 2];
    float reverb[M_BLOCK_FRAMES];
    float chorus[M_BLOCK_FRAMES];
    float *target = out;
    while (frames > 0) {
        const size_t count = MIN(frames, (size_t)M_BLOCK_FRAMES);
        memset(dry, 0, sizeof(dry));
        memset(reverb, 0, sizeof(reverb));
        memset(chorus, 0, sizeof(chorus));
        const uint32_t shortest = synth->sample_rate / M_MIN_NOTE_DIVISOR;
        for (int i = 0; i < M_VOICE_COUNT; i++) {
            M_SLOT *const slot = &synth->slots[i];
            if (!M_IsPlaying(slot)) {
                continue;
            }
            MidiSf2Voice_Render(&slot->voice, dry, reverb, chorus, count);
            if (slot->frames < shortest) {
                slot->frames += (uint32_t)count;
                M_ReleaseIfFree(synth, slot);
            }
        }
        MidiSf2Effects_Process(synth->effects, reverb, chorus, dry, count);
        const float gain = synth->master_volume * M_MIX_GAIN;
        for (size_t i = 0; i < count * 2; i++) {
            target[i] = dry[i] * gain;
        }
        target += count * 2;
        frames -= count;
    }
}

void MidiSf2Synth_Reset(MIDI_SF2_SYNTH *const synth)
{
    for (int i = 0; i < M_CHANNEL_COUNT; i++) {
        uint8_t *const controllers = synth->channels[i].state.controllers;
        controllers[64] = 0;
        controllers[66] = 0;
    }
    for (int i = 0; i < M_VOICE_COUNT; i++) {
        M_SLOT *const slot = &synth->slots[i];
        slot->key_down = false;
        slot->sostenuto = false;
        MidiSf2Voice_Release(&slot->voice);
    }
}

void MidiSf2Synth_Destroy(MIDI_SF2_SYNTH *const synth)
{
    if (synth == nullptr) {
        return;
    }
    MidiSf2Effects_Destroy(synth->effects);
    Allocator_Free(synth->allocator, synth, sizeof(*synth));
}
