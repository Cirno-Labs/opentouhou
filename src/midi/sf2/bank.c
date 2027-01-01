#include "midi/sf2/bank.h"

#include "core/base/array.h"
#include "core/base/utils.h"
#include "core/io/reader.h"

#include <string.h>

// An SF2 file is a RIFF sfbk form. Its sdta list holds the 16-bit samples
// in an smpl chunk; its pdta list holds nine chunks of fixed-size records,
// each ending in a terminal record. A preset header points at its bags
// (zones), a bag at its generators and modulators, and an instrument
// generator at an instrument, whose zones point at samples the same way.

#define M_PHDR_SIZE 38
#define M_BAG_SIZE 4
#define M_MOD_SIZE 10
#define M_GEN_SIZE 4
#define M_INST_SIZE 22
#define M_SHDR_SIZE 46
#define M_ROM_SAMPLE 0x8000
#define M_DEFAULT_MODULATOR_COUNT 10

typedef ARRAY(MIDI_SF2_MODULATOR) M_MODULATOR_ARRAY;
typedef ARRAY(MIDI_SF2_REGION) M_REGION_ARRAY;
typedef ARRAY(uint32_t) M_OFFSET_ARRAY;

struct MIDI_SF2_PRESET {
    uint16_t bank;
    uint8_t program;
    const MIDI_SF2_REGION *regions;
    size_t region_count;
};

struct MIDI_SF2_BANK {
    const ALLOCATOR *allocator;
    int16_t *data;
    size_t data_count;
    MIDI_SF2_SAMPLE *samples;
    size_t sample_count;
    MIDI_SF2_PRESET *presets;
    size_t preset_count;
    M_REGION_ARRAY regions;
    M_MODULATOR_ARRAY modulators;
};

// Is one chunk of the pdta list: its records, not counting the terminal
// one.
typedef struct {
    const uint8_t *data;
    size_t count;
} M_RECORDS;

// Is a zone's generators and modulators, as they resolve at one level.
typedef struct {
    int32_t generators[MIDI_SF2_GEN_COUNT];
    M_MODULATOR_ARRAY modulators;
} M_ZONE;

typedef struct {
    MIDI_SF2_BANK *bank;
    M_RECORDS phdr;
    M_RECORDS pbag;
    M_RECORDS pmod;
    M_RECORDS pgen;
    M_RECORDS inst;
    M_RECORDS ibag;
    M_RECORDS imod;
    M_RECORDS igen;
    M_RECORDS shdr;
    // Holds where each region's modulators start in the bank's list, until
    // the list stops growing.
    M_OFFSET_ARRAY modulator_offsets;
} M_LOAD;

// Lists the modulators that SF2 2.04 section 8.4 puts in every instrument.
// Velocity to filter cutoff acts only from velocity 64 up, as in FluidSynth,
// which the target banks are voiced for. Pitch wheel moves fine tune.
static const MIDI_SF2_MODULATOR
    m_DefaultModulators[M_DEFAULT_MODULATOR_COUNT] = {
        { 0x0502, MIDI_SF2_GEN_INITIAL_ATTENUATION, 960, 0x0000, 0 },
        { 0x0102, MIDI_SF2_GEN_INITIAL_FILTER_FC, -2400, 0x0c02, 0 },
        { 0x000d, MIDI_SF2_GEN_VIB_LFO_TO_PITCH, 50, 0x0000, 0 },
        { 0x0081, MIDI_SF2_GEN_VIB_LFO_TO_PITCH, 50, 0x0000, 0 },
        { 0x0587, MIDI_SF2_GEN_INITIAL_ATTENUATION, 960, 0x0000, 0 },
        { 0x028a, MIDI_SF2_GEN_PAN, 1000, 0x0000, 0 },
        { 0x058b, MIDI_SF2_GEN_INITIAL_ATTENUATION, 960, 0x0000, 0 },
        { 0x00db, MIDI_SF2_GEN_REVERB_EFFECTS_SEND, 200, 0x0000, 0 },
        { 0x00dd, MIDI_SF2_GEN_CHORUS_EFFECTS_SEND, 200, 0x0000, 0 },
        { 0x020e, MIDI_SF2_GEN_FINE_TUNE, 12700, 0x0010, 0 },
    };

static bool M_IsPresetGenerator(const int generator)
{
    switch (generator) {
    case MIDI_SF2_GEN_START_ADDRS_OFFSET:
    case MIDI_SF2_GEN_END_ADDRS_OFFSET:
    case MIDI_SF2_GEN_STARTLOOP_ADDRS_OFFSET:
    case MIDI_SF2_GEN_ENDLOOP_ADDRS_OFFSET:
    case MIDI_SF2_GEN_START_ADDRS_COARSE_OFFSET:
    case MIDI_SF2_GEN_END_ADDRS_COARSE_OFFSET:
    case MIDI_SF2_GEN_STARTLOOP_ADDRS_COARSE_OFFSET:
    case MIDI_SF2_GEN_ENDLOOP_ADDRS_COARSE_OFFSET:
    case MIDI_SF2_GEN_KEYNUM:
    case MIDI_SF2_GEN_VELOCITY:
    case MIDI_SF2_GEN_SAMPLE_MODES:
    case MIDI_SF2_GEN_EXCLUSIVE_CLASS:
    case MIDI_SF2_GEN_OVERRIDING_ROOT_KEY:
        return false;
    default:
        return generator < MIDI_SF2_GEN_COUNT;
    }
}

static void M_SetDefaults(M_ZONE *const zone)
{
    memset(zone->generators, 0, sizeof(zone->generators));
    zone->generators[MIDI_SF2_GEN_INITIAL_FILTER_FC] = 13500;
    static const int timecents[] = {
        MIDI_SF2_GEN_DELAY_MOD_LFO,   MIDI_SF2_GEN_DELAY_VIB_LFO,
        MIDI_SF2_GEN_DELAY_MOD_ENV,   MIDI_SF2_GEN_ATTACK_MOD_ENV,
        MIDI_SF2_GEN_HOLD_MOD_ENV,    MIDI_SF2_GEN_DECAY_MOD_ENV,
        MIDI_SF2_GEN_RELEASE_MOD_ENV, MIDI_SF2_GEN_DELAY_VOL_ENV,
        MIDI_SF2_GEN_ATTACK_VOL_ENV,  MIDI_SF2_GEN_HOLD_VOL_ENV,
        MIDI_SF2_GEN_DECAY_VOL_ENV,   MIDI_SF2_GEN_RELEASE_VOL_ENV,
    };
    for (size_t i = 0; i < sizeof(timecents) / sizeof(timecents[0]); i++) {
        zone->generators[timecents[i]] = -12000;
    }
    zone->generators[MIDI_SF2_GEN_KEY_RANGE] = 127 << 8;
    zone->generators[MIDI_SF2_GEN_VEL_RANGE] = 127 << 8;
    zone->generators[MIDI_SF2_GEN_KEYNUM] = -1;
    zone->generators[MIDI_SF2_GEN_VELOCITY] = -1;
    zone->generators[MIDI_SF2_GEN_SCALE_TUNING] = 100;
    zone->generators[MIDI_SF2_GEN_OVERRIDING_ROOT_KEY] = -1;
}

static bool M_IsSameModulator(
    const MIDI_SF2_MODULATOR *const a, const MIDI_SF2_MODULATOR *const b)
{
    return a->source == b->source && a->destination == b->destination
        && a->amount_source == b->amount_source && a->transform == b->transform;
}

// Puts modulator in list, replacing one with the same identity.
static void M_PutModulator(
    M_MODULATOR_ARRAY *const list, const MIDI_SF2_MODULATOR *const modulator)
{
    for (int32_t i = 0; i < list->count; i++) {
        if (M_IsSameModulator(&list->items[i], modulator)) {
            list->items[i] = *modulator;
            return;
        }
    }
    Array_Append(list, *modulator);
}

static uint16_t M_U16(const uint8_t *const data)
{
    return (uint16_t)(data[0] | data[1] << 8);
}

static uint32_t M_U32(const uint8_t *const data)
{
    return (uint32_t)data[0] | (uint32_t)data[1] << 8 | (uint32_t)data[2] << 16
        | (uint32_t)data[3] << 24;
}

static RESULT M_ReadRecords(
    READER *const chunk, const size_t record_size, const size_t minimum,
    const char *const name, M_RECORDS *const out)
{
    const size_t size = Reader_Remaining(chunk);
    FAIL_IF(
        size % record_size != 0 || size / record_size < minimum,
        "SF2 %s chunk has a bad size %zu", name, size);
    out->data = Reader_Borrow(chunk, size);
    out->count = size / record_size - 1;
    return Reader_Result(chunk);
}

// Returns the first generator and the first modulator of bag, and the ones
// of the next bag as their ends.
static void M_GetBag(
    const M_RECORDS *const bags, const size_t bag, uint16_t *const generator,
    uint16_t *const generator_end, uint16_t *const modulator,
    uint16_t *const modulator_end)
{
    const uint8_t *const record = &bags->data[bag * M_BAG_SIZE];
    *generator = M_U16(record);
    *modulator = M_U16(record + 2);
    *generator_end = M_U16(record + M_BAG_SIZE);
    *modulator_end = M_U16(record + M_BAG_SIZE + 2);
}

// Checks that the bags from first to end, the end's terminal included, point
// at generators and modulators in order and in range.
static RESULT M_CheckBags(
    const M_RECORDS *const bags, const M_RECORDS *const generators,
    const M_RECORDS *const modulators, const char *const name)
{
    uint16_t last_generator = 0;
    uint16_t last_modulator = 0;
    for (size_t i = 0; i <= bags->count; i++) {
        const uint16_t generator = M_U16(&bags->data[i * M_BAG_SIZE]);
        const uint16_t modulator = M_U16(&bags->data[i * M_BAG_SIZE + 2]);
        FAIL_IF(
            generator < last_generator || generator > generators->count
                || modulator < last_modulator || modulator > modulators->count,
            "SF2 %s bag %zu is out of range", name, i);
        last_generator = generator;
        last_modulator = modulator;
    }
    return OK;
}

// Reads the generators and modulators of one zone over what zone holds.
static void M_ReadZone(
    const M_RECORDS *const bags, const M_RECORDS *const generators,
    const M_RECORDS *const modulators, const size_t bag, M_ZONE *const zone)
{
    uint16_t generator = 0;
    uint16_t generator_end = 0;
    uint16_t modulator = 0;
    uint16_t modulator_end = 0;
    M_GetBag(bags, bag, &generator, &generator_end, &modulator, &modulator_end);
    for (uint16_t i = generator; i < generator_end; i++) {
        const uint8_t *const record = &generators->data[i * M_GEN_SIZE];
        const uint16_t kind = M_U16(record);
        if (kind >= MIDI_SF2_GEN_COUNT) {
            continue;
        }
        const bool is_range =
            kind == MIDI_SF2_GEN_KEY_RANGE || kind == MIDI_SF2_GEN_VEL_RANGE;
        const uint16_t raw = M_U16(record + 2);
        zone->generators[kind] = is_range ? raw : (int16_t)raw;
    }
    for (uint16_t i = modulator; i < modulator_end; i++) {
        const uint8_t *const record = &modulators->data[i * M_MOD_SIZE];
        const MIDI_SF2_MODULATOR read = {
            .source = M_U16(record),
            .destination = M_U16(record + 2),
            .amount = (int16_t)M_U16(record + 4),
            .amount_source = M_U16(record + 6),
            .transform = M_U16(record + 8),
        };
        M_PutModulator(&zone->modulators, &read);
    }
}

// Returns whether the zone at bag ends in a generator of kind, which makes
// it a local zone rather than a global one.
static bool M_EndsWith(
    const M_RECORDS *const bags, const M_RECORDS *const generators,
    const size_t bag, const uint16_t kind)
{
    uint16_t generator = 0;
    uint16_t generator_end = 0;
    uint16_t modulator = 0;
    uint16_t modulator_end = 0;
    M_GetBag(bags, bag, &generator, &generator_end, &modulator, &modulator_end);
    return generator_end > generator
        && M_U16(&generators->data[(generator_end - 1) * M_GEN_SIZE]) == kind;
}

static void M_CopyZone(M_ZONE *const to, const M_ZONE *const from)
{
    memcpy(to->generators, from->generators, sizeof(to->generators));
    Array_Clear(&to->modulators);
    Array_AppendSlice(
        &to->modulators, from->modulators.items, from->modulators.count);
}

// Narrows the range packed in *range, low byte first, by other. Returns
// false when nothing is left.
static bool M_Intersect(int32_t *const range, const int32_t other)
{
    const int32_t low = MAX(*range & 0xff, other & 0xff);
    const int32_t high = MIN(*range >> 8 & 0xff, other >> 8 & 0xff);
    *range = low | high << 8;
    return low <= high;
}

// Adds a region for an instrument zone played through a preset zone.
static void M_AddRegion(
    M_LOAD *const load, const M_ZONE *const preset, const M_ZONE *const zone)
{
    MIDI_SF2_BANK *const bank = load->bank;
    MIDI_SF2_REGION region = {};
    for (int i = 0; i < MIDI_SF2_GEN_COUNT; i++) {
        region.generators[i] = zone->generators[i];
        if (M_IsPresetGenerator(i) && i != MIDI_SF2_GEN_INSTRUMENT
            && i != MIDI_SF2_GEN_KEY_RANGE && i != MIDI_SF2_GEN_VEL_RANGE
            && i != MIDI_SF2_GEN_SAMPLE_ID) {
            region.generators[i] += preset->generators[i];
        }
    }
    int32_t *const keys = &region.generators[MIDI_SF2_GEN_KEY_RANGE];
    int32_t *const velocities = &region.generators[MIDI_SF2_GEN_VEL_RANGE];
    if (!M_Intersect(keys, preset->generators[MIDI_SF2_GEN_KEY_RANGE])
        || !M_Intersect(
            velocities, preset->generators[MIDI_SF2_GEN_VEL_RANGE])) {
        return;
    }
    region.key_low = (uint8_t)(*keys & 0xff);
    region.key_high = (uint8_t)(*keys >> 8);
    region.velocity_low = (uint8_t)(*velocities & 0xff);
    region.velocity_high = (uint8_t)(*velocities >> 8);
    region.sample = &bank->samples[zone->generators[MIDI_SF2_GEN_SAMPLE_ID]];

    // Preset modulators add to the instrument's with the same identity.
    const uint32_t offset = (uint32_t)bank->modulators.count;
    Array_AppendSlice(
        &bank->modulators, zone->modulators.items, zone->modulators.count);
    for (int32_t i = 0; i < preset->modulators.count; i++) {
        const MIDI_SF2_MODULATOR *const add = &preset->modulators.items[i];
        bool found = false;
        for (int32_t j = (int32_t)offset; j < bank->modulators.count; j++) {
            MIDI_SF2_MODULATOR *const modulator = &bank->modulators.items[j];
            if (M_IsSameModulator(modulator, add)) {
                modulator->amount = (int16_t)CLAMP(
                    modulator->amount + add->amount, INT16_MIN, INT16_MAX);
                found = true;
                break;
            }
        }
        if (!found) {
            Array_Append(&bank->modulators, *add);
        }
    }
    region.modulator_count = (uint32_t)bank->modulators.count - offset;
    Array_Append(&bank->regions, region);
    Array_Append(&load->modulator_offsets, offset);
}

// Adds the regions of an instrument played through a preset zone.
static RESULT M_AddInstrument(
    M_LOAD *const load, const M_ZONE *const preset, const size_t instrument,
    M_ZONE *const global, M_ZONE *const zone)
{
    const size_t first = M_U16(&load->inst.data[instrument * M_INST_SIZE + 20]);
    const size_t end =
        M_U16(&load->inst.data[(instrument + 1) * M_INST_SIZE + 20]);
    M_SetDefaults(global);
    Array_Clear(&global->modulators);
    Array_AppendSlice(
        &global->modulators, m_DefaultModulators, M_DEFAULT_MODULATOR_COUNT);
    for (size_t bag = first; bag < end; bag++) {
        const bool is_local =
            M_EndsWith(&load->ibag, &load->igen, bag, MIDI_SF2_GEN_SAMPLE_ID);
        if (!is_local) {
            if (bag == first) {
                M_ReadZone(&load->ibag, &load->igen, &load->imod, bag, global);
            }
            continue;
        }
        M_CopyZone(zone, global);
        M_ReadZone(&load->ibag, &load->igen, &load->imod, bag, zone);
        const int32_t sample = zone->generators[MIDI_SF2_GEN_SAMPLE_ID];
        FAIL_IF(
            sample < 0 || (size_t)(uint16_t)sample >= load->bank->sample_count,
            "SF2 instrument %zu names sample %d", instrument, sample);
        zone->generators[MIDI_SF2_GEN_SAMPLE_ID] = (uint16_t)sample;
        const uint8_t *const header =
            &load->shdr.data[(size_t)(uint16_t)sample * M_SHDR_SIZE];
        if ((M_U16(header + 44) & M_ROM_SAMPLE) == 0) {
            M_AddRegion(load, preset, zone);
        }
    }
    return OK;
}

typedef struct {
    M_ZONE preset_global;
    M_ZONE preset;
    M_ZONE instrument_global;
    M_ZONE instrument;
} M_SCRATCH;

static RESULT M_AddPreset(
    M_LOAD *const load, const size_t index, M_SCRATCH *const scratch)
{
    const uint8_t *const header = &load->phdr.data[index * M_PHDR_SIZE];
    const size_t first = M_U16(header + 24);
    const size_t end = M_U16(header + M_PHDR_SIZE + 24);
    // A preset's generators are offsets from the instrument's, so they
    // start at 0 rather than at the defaults.
    M_ZONE *const global = &scratch->preset_global;
    memset(global->generators, 0, sizeof(global->generators));
    global->generators[MIDI_SF2_GEN_KEY_RANGE] = 127 << 8;
    global->generators[MIDI_SF2_GEN_VEL_RANGE] = 127 << 8;
    Array_Clear(&global->modulators);
    for (size_t bag = first; bag < end; bag++) {
        const bool is_local =
            M_EndsWith(&load->pbag, &load->pgen, bag, MIDI_SF2_GEN_INSTRUMENT);
        if (!is_local) {
            if (bag == first) {
                M_ReadZone(&load->pbag, &load->pgen, &load->pmod, bag, global);
            }
            continue;
        }
        M_ZONE *const zone = &scratch->preset;
        M_CopyZone(zone, global);
        M_ReadZone(&load->pbag, &load->pgen, &load->pmod, bag, zone);
        const int32_t instrument = zone->generators[MIDI_SF2_GEN_INSTRUMENT];
        FAIL_IF(
            instrument < 0 || (size_t)(uint16_t)instrument >= load->inst.count,
            "SF2 preset %zu names instrument %d", index, instrument);
        MUST(M_AddInstrument(
            load, zone, (uint16_t)instrument, &scratch->instrument_global,
            &scratch->instrument));
    }
    return OK;
}

static RESULT M_ReadSamples(M_LOAD *const load)
{
    MIDI_SF2_BANK *const bank = load->bank;
    bank->sample_count = load->shdr.count;
    if (bank->sample_count == 0) {
        return OK;
    }
    bank->samples = Allocator_AllocZ(
        bank->allocator, bank->sample_count * sizeof(MIDI_SF2_SAMPLE));
    for (size_t i = 0; i < bank->sample_count; i++) {
        const uint8_t *const header = &load->shdr.data[i * M_SHDR_SIZE];
        MIDI_SF2_SAMPLE *const sample = &bank->samples[i];
        sample->start = M_U32(header + 20);
        sample->end = M_U32(header + 24);
        sample->loop_start = M_U32(header + 28);
        sample->loop_end = M_U32(header + 32);
        sample->sample_rate = M_U32(header + 36);
        sample->original_key = header[40];
        sample->correction = (int8_t)header[41];
        const bool is_rom = (M_U16(header + 44) & M_ROM_SAMPLE) != 0;
        FAIL_IF(
            !is_rom
                && (sample->start > sample->end
                    || sample->end > bank->data_count
                    || sample->sample_rate == 0),
            "SF2 sample %zu is out of range", i);
        // Banks often have loops past their sample; keep them inside.
        sample->loop_start =
            CLAMP(sample->loop_start, sample->start, sample->end);
        sample->loop_end =
            CLAMP(sample->loop_end, sample->loop_start, sample->end);
        if (sample->original_key > 127) {
            sample->original_key = 60;
        }
    }
    return OK;
}

static RESULT M_ReadPdta(M_LOAD *const load, READER *const list)
{
    static const struct {
        char id[5];
        size_t size;
        size_t minimum;
        size_t offset;
    } chunks[] = {
        { "phdr", M_PHDR_SIZE, 2, offsetof(M_LOAD, phdr) },
        { "pbag", M_BAG_SIZE, 1, offsetof(M_LOAD, pbag) },
        { "pmod", M_MOD_SIZE, 1, offsetof(M_LOAD, pmod) },
        { "pgen", M_GEN_SIZE, 1, offsetof(M_LOAD, pgen) },
        { "inst", M_INST_SIZE, 2, offsetof(M_LOAD, inst) },
        { "ibag", M_BAG_SIZE, 1, offsetof(M_LOAD, ibag) },
        { "imod", M_MOD_SIZE, 1, offsetof(M_LOAD, imod) },
        { "igen", M_GEN_SIZE, 1, offsetof(M_LOAD, igen) },
        { "shdr", M_SHDR_SIZE, 1, offsetof(M_LOAD, shdr) },
    };
    bool found[9] = {};
    while (Reader_Remaining(list) >= 8) {
        char id[4];
        Reader_ReadBytes(list, id, sizeof(id));
        const uint32_t size = Reader_ReadU32(list);
        READER chunk = Reader_Slice(list, size);
        MUST(Reader_Result(list));
        Reader_Skip(list, MIN(size & 1, Reader_Remaining(list)));
        for (size_t i = 0; i < 9; i++) {
            if (memcmp(id, chunks[i].id, 4) == 0) {
                M_RECORDS *const records =
                    (M_RECORDS *)((uint8_t *)load + chunks[i].offset);
                MUST(M_ReadRecords(
                    &chunk, chunks[i].size, chunks[i].minimum, chunks[i].id,
                    records));
                found[i] = true;
            }
        }
    }
    for (size_t i = 0; i < 9; i++) {
        FAIL_IF(!found[i], "SF2 has no %.4s chunk", chunks[i].id);
    }
    return OK;
}

static RESULT M_ReadSdta(MIDI_SF2_BANK *const bank, READER *const list)
{
    while (Reader_Remaining(list) >= 8) {
        char id[4];
        Reader_ReadBytes(list, id, sizeof(id));
        const uint32_t size = Reader_ReadU32(list);
        READER chunk = Reader_Slice(list, size);
        MUST(Reader_Result(list));
        Reader_Skip(list, MIN(size & 1, Reader_Remaining(list)));
        if (memcmp(id, "smpl", 4) != 0 || bank->data != nullptr) {
            continue;
        }
        bank->data_count = size / 2;
        if (bank->data_count == 0) {
            continue;
        }
        bank->data = Allocator_Alloc(
            bank->allocator, bank->data_count * sizeof(int16_t));
        for (size_t i = 0; i < bank->data_count; i++) {
            bank->data[i] = Reader_ReadI16(&chunk);
        }
    }
    return OK;
}

static RESULT M_ReadFile(M_LOAD *const load, READER *const reader)
{
    char id[4];
    Reader_ReadBytes(reader, id, sizeof(id));
    const uint32_t size = Reader_ReadU32(reader);
    char form[4];
    Reader_ReadBytes(reader, form, sizeof(form));
    MUST(Reader_Result(reader));
    FAIL_IF(
        memcmp(id, "RIFF", 4) != 0 || memcmp(form, "sfbk", 4) != 0 || size < 4,
        "file is not an SF2 bank");
    READER body = Reader_Slice(reader, MIN(size - 4, Reader_Remaining(reader)));
    bool has_pdta = false;
    while (Reader_Remaining(&body) >= 12) {
        Reader_ReadBytes(&body, id, sizeof(id));
        const uint32_t chunk_size = Reader_ReadU32(&body);
        READER chunk = Reader_Slice(&body, chunk_size);
        MUST(Reader_Result(&body));
        Reader_Skip(&body, MIN(chunk_size & 1, Reader_Remaining(&body)));
        if (memcmp(id, "LIST", 4) != 0 || chunk_size < 4) {
            continue;
        }
        Reader_ReadBytes(&chunk, form, sizeof(form));
        if (memcmp(form, "sdta", 4) == 0) {
            MUST(M_ReadSdta(load->bank, &chunk));
        } else if (memcmp(form, "pdta", 4) == 0) {
            MUST(M_ReadPdta(load, &chunk));
            has_pdta = true;
        }
    }
    FAIL_IF(!has_pdta, "SF2 has no pdta list");
    return OK;
}

// Checks every index of the hydra before any of it is followed.
static RESULT M_CheckIndices(const M_LOAD *const load)
{
    MUST(M_CheckBags(&load->pbag, &load->pgen, &load->pmod, "preset"));
    MUST(M_CheckBags(&load->ibag, &load->igen, &load->imod, "instrument"));
    uint16_t last = 0;
    for (size_t i = 0; i <= load->phdr.count; i++) {
        const uint16_t bag = M_U16(&load->phdr.data[i * M_PHDR_SIZE + 24]);
        FAIL_IF(
            bag < last || bag > load->pbag.count,
            "SF2 preset %zu has bags out of range", i);
        last = bag;
    }
    last = 0;
    for (size_t i = 0; i <= load->inst.count; i++) {
        const uint16_t bag = M_U16(&load->inst.data[i * M_INST_SIZE + 20]);
        FAIL_IF(
            bag < last || bag > load->ibag.count,
            "SF2 instrument %zu has bags out of range", i);
        last = bag;
    }
    return OK;
}

static RESULT M_Build(M_LOAD *const load)
{
    MUST(M_CheckIndices(load));
    MUST(M_ReadSamples(load));
    MIDI_SF2_BANK *const bank = load->bank;
    bank->preset_count = load->phdr.count;
    if (bank->preset_count > 0) {
        bank->presets = Allocator_AllocZ(
            bank->allocator, bank->preset_count * sizeof(MIDI_SF2_PRESET));
    }
    M_SCRATCH scratch = {};
    M_ZONE *const zones[] = {
        &scratch.preset_global,
        &scratch.preset,
        &scratch.instrument_global,
        &scratch.instrument,
    };
    for (size_t i = 0; i < 4; i++) {
        Array_Create(&zones[i]->modulators, bank->allocator);
    }
    // The regions hold indices until the arrays stop growing.
    M_OFFSET_ARRAY region_offsets;
    Array_Create(&region_offsets, bank->allocator);
    RESULT result = OK;
    for (size_t i = 0; i < bank->preset_count && IS_OK(result); i++) {
        const uint8_t *const header = &load->phdr.data[i * M_PHDR_SIZE];
        bank->presets[i].program = (uint8_t)M_U16(header + 20);
        bank->presets[i].bank = M_U16(header + 22);
        Array_Append(&region_offsets, (uint32_t)bank->regions.count);
        result = M_AddPreset(load, i, &scratch);
    }
    for (size_t i = 0; i < 4; i++) {
        Array_Free(&zones[i]->modulators);
    }
    for (size_t i = 0; IS_OK(result) && i < bank->preset_count; i++) {
        const size_t first = region_offsets.items[i];
        const size_t end = i + 1 < bank->preset_count
            ? region_offsets.items[i + 1]
            : (size_t)bank->regions.count;
        bank->presets[i].regions = &bank->regions.items[first];
        bank->presets[i].region_count = end - first;
    }
    for (int32_t i = 0; IS_OK(result) && i < bank->regions.count; i++) {
        const uint32_t offset = load->modulator_offsets.items[i];
        bank->regions.items[i].modulators = &bank->modulators.items[offset];
    }
    Array_Free(&region_offsets);
    return result;
}

RESULT MidiSf2Bank_Load(
    const uint8_t *const data, const size_t size,
    const ALLOCATOR *const allocator, MIDI_SF2_BANK **const out)
{
    *out = nullptr;
    MIDI_SF2_BANK *const bank = Allocator_AllocZ(allocator, sizeof(*bank));
    bank->allocator = allocator;
    Array_Create(&bank->regions, allocator);
    Array_Create(&bank->modulators, allocator);
    M_LOAD load = { .bank = bank };
    Array_Create(&load.modulator_offsets, allocator);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, "SF2");
    RESULT result = M_ReadFile(&load, &reader);
    if (IS_OK(result)) {
        result = M_Build(&load);
    }
    Reader_Close(&reader);
    Array_Free(&load.modulator_offsets);
    if (!IS_OK(result)) {
        MidiSf2Bank_Free(bank);
        return result;
    }
    *out = bank;
    return OK;
}

void MidiSf2Bank_Free(MIDI_SF2_BANK *const bank)
{
    if (bank == nullptr) {
        return;
    }
    const ALLOCATOR *const allocator = bank->allocator;
    if (bank->data != nullptr) {
        Allocator_Free(allocator, bank->data, bank->data_count * 2);
    }
    if (bank->samples != nullptr) {
        Allocator_Free(
            allocator, bank->samples,
            bank->sample_count * sizeof(MIDI_SF2_SAMPLE));
    }
    if (bank->presets != nullptr) {
        Allocator_Free(
            allocator, bank->presets,
            bank->preset_count * sizeof(MIDI_SF2_PRESET));
    }
    Array_Free(&bank->regions);
    Array_Free(&bank->modulators);
    Allocator_Free(allocator, bank, sizeof(*bank));
}

const MIDI_SF2_PRESET *MidiSf2Bank_FindPreset(
    const MIDI_SF2_BANK *const bank, const uint16_t bank_number,
    const uint8_t program)
{
    for (size_t i = 0; i < bank->preset_count; i++) {
        const MIDI_SF2_PRESET *const preset = &bank->presets[i];
        if (preset->bank == bank_number && preset->program == program) {
            return preset;
        }
    }
    return nullptr;
}

const MIDI_SF2_REGION *MidiSf2Bank_GetRegions(
    const MIDI_SF2_PRESET *const preset, size_t *const count)
{
    *count = preset->region_count;
    return preset->regions;
}

const int16_t *MidiSf2Bank_GetSampleData(
    const MIDI_SF2_BANK *const bank, size_t *const count)
{
    *count = bank->data_count;
    return bank->data;
}
