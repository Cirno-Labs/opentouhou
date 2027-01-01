#include "tests/midi/sf2/builder.h"

#include "tests/test.h"

#include "core/base/array.h"

#include <string.h>

typedef ARRAY(uint8_t) M_BYTES;

static void M_U16(M_BYTES *const bytes, const uint32_t value)
{
    Array_Append(bytes, (uint8_t)value);
    Array_Append(bytes, (uint8_t)(value >> 8));
}

static void M_U32(M_BYTES *const bytes, const uint32_t value)
{
    M_U16(bytes, value & 0xffff);
    M_U16(bytes, value >> 16);
}

static void M_Name(M_BYTES *const bytes, const size_t size)
{
    for (size_t i = 0; i < size; i++) {
        Array_Append(bytes, (uint8_t)0);
    }
}

// Starts a chunk and returns where its size goes.
static int32_t M_Begin(M_BYTES *const bytes, const char *const id)
{
    Array_AppendSlice(bytes, (const uint8_t *)id, 4);
    const int32_t at = bytes->count;
    M_U32(bytes, 0);
    return at;
}

static void M_End(M_BYTES *const bytes, const int32_t at)
{
    const uint32_t size = (uint32_t)(bytes->count - at - 4);
    for (int i = 0; i < 4; i++) {
        bytes->items[at + i] = (uint8_t)(size >> (8 * i));
    }
}

// Writes the bag, modulator and generator chunks of a list of zone lists.
static void M_WriteZones(
    M_BYTES *const bytes, const char *const prefix,
    const TEST_SF2_ZONE *const *const zones, const size_t *const counts,
    const size_t owner_count)
{
    char id[5] = { prefix[0], 'b', 'a', 'g', 0 };
    int32_t at = M_Begin(bytes, id);
    uint32_t generator = 0;
    uint32_t modulator = 0;
    for (size_t i = 0; i < owner_count; i++) {
        for (size_t j = 0; j < counts[i]; j++) {
            M_U16(bytes, generator);
            M_U16(bytes, modulator);
            generator += (uint32_t)zones[i][j].generator_count;
            modulator += (uint32_t)zones[i][j].modulator_count;
        }
    }
    M_U16(bytes, generator);
    M_U16(bytes, modulator);
    M_End(bytes, at);

    memcpy(id + 1, "mod", 3);
    at = M_Begin(bytes, id);
    for (size_t i = 0; i < owner_count; i++) {
        for (size_t j = 0; j < counts[i]; j++) {
            const TEST_SF2_ZONE *const zone = &zones[i][j];
            for (size_t k = 0; k < zone->modulator_count; k++) {
                const MIDI_SF2_MODULATOR *const mod = &zone->modulators[k];
                M_U16(bytes, mod->source);
                M_U16(bytes, mod->destination);
                M_U16(bytes, (uint16_t)mod->amount);
                M_U16(bytes, mod->amount_source);
                M_U16(bytes, mod->transform);
            }
        }
    }
    M_Name(bytes, 10);
    M_End(bytes, at);

    memcpy(id + 1, "gen", 3);
    at = M_Begin(bytes, id);
    for (size_t i = 0; i < owner_count; i++) {
        for (size_t j = 0; j < counts[i]; j++) {
            const TEST_SF2_ZONE *const zone = &zones[i][j];
            for (size_t k = 0; k < zone->generator_count; k++) {
                M_U16(bytes, zone->generators[k].kind);
                M_U16(bytes, zone->generators[k].amount);
            }
        }
    }
    M_Name(bytes, 4);
    M_End(bytes, at);
}

uint8_t *TestSf2_Build(const TEST_SF2 *const sf2, size_t *const size)
{
    M_BYTES bytes;
    Array_Create(&bytes, &g_HeapAllocator);
    const int32_t riff = M_Begin(&bytes, "RIFF");
    Array_AppendSlice(&bytes, (const uint8_t *)"sfbk", 4);

    int32_t list = M_Begin(&bytes, "LIST");
    Array_AppendSlice(&bytes, (const uint8_t *)"sdta", 4);
    int32_t at = M_Begin(&bytes, "smpl");
    for (size_t i = 0; i < sf2->data_count; i++) {
        M_U16(&bytes, (uint16_t)sf2->data[i]);
    }
    M_End(&bytes, at);
    M_End(&bytes, list);

    list = M_Begin(&bytes, "LIST");
    Array_AppendSlice(&bytes, (const uint8_t *)"pdta", 4);
    at = M_Begin(&bytes, "phdr");
    uint32_t bag = 0;
    for (size_t i = 0; i <= sf2->preset_count; i++) {
        const bool last = i == sf2->preset_count;
        M_Name(&bytes, 20);
        M_U16(&bytes, last ? 0 : sf2->presets[i].program);
        M_U16(&bytes, last ? 0 : sf2->presets[i].bank);
        M_U16(&bytes, bag);
        M_Name(&bytes, 12);
        bag += last ? 0 : (uint32_t)sf2->presets[i].zone_count;
    }
    M_End(&bytes, at);
    const TEST_SF2_ZONE *zones[16];
    size_t counts[16];
    CHECK(sf2->preset_count <= 16 && sf2->instrument_count <= 16);
    for (size_t i = 0; i < sf2->preset_count; i++) {
        zones[i] = sf2->presets[i].zones;
        counts[i] = sf2->presets[i].zone_count;
    }
    M_WriteZones(&bytes, "p", zones, counts, sf2->preset_count);

    at = M_Begin(&bytes, "inst");
    bag = 0;
    for (size_t i = 0; i <= sf2->instrument_count; i++) {
        M_Name(&bytes, 20);
        M_U16(&bytes, bag);
        if (i < sf2->instrument_count) {
            bag += (uint32_t)sf2->instruments[i].zone_count;
        }
    }
    M_End(&bytes, at);
    for (size_t i = 0; i < sf2->instrument_count; i++) {
        zones[i] = sf2->instruments[i].zones;
        counts[i] = sf2->instruments[i].zone_count;
    }
    M_WriteZones(&bytes, "i", zones, counts, sf2->instrument_count);

    at = M_Begin(&bytes, "shdr");
    for (size_t i = 0; i <= sf2->sample_count; i++) {
        const MIDI_SF2_SAMPLE sample =
            i < sf2->sample_count ? sf2->samples[i] : (MIDI_SF2_SAMPLE) {};
        M_Name(&bytes, 20);
        M_U32(&bytes, sample.start);
        M_U32(&bytes, sample.end);
        M_U32(&bytes, sample.loop_start);
        M_U32(&bytes, sample.loop_end);
        M_U32(&bytes, sample.sample_rate);
        Array_Append(&bytes, sample.original_key);
        Array_Append(&bytes, (uint8_t)sample.correction);
        M_U16(&bytes, 0);
        M_U16(&bytes, 1);
    }
    M_End(&bytes, at);
    M_End(&bytes, list);
    M_End(&bytes, riff);

    *size = (size_t)bytes.count;
    uint8_t *const data = Allocator_Alloc(&g_HeapAllocator, *size);
    memcpy(data, bytes.items, *size);
    Array_Free(&bytes);
    return data;
}

void TestSf2_Free(uint8_t *const data, const size_t size)
{
    Allocator_Free(&g_HeapAllocator, data, size);
}

MIDI_SF2_BANK *TestSf2_Load(const TEST_SF2 *const sf2)
{
    size_t size = 0;
    uint8_t *const data = TestSf2_Build(sf2, &size);
    MIDI_SF2_BANK *bank = nullptr;
    CHECK(Result_Log(
        MidiSf2Bank_Load(data, size, &g_HeapAllocator, &bank),
        LOG_LEVEL_ERROR));
    TestSf2_Free(data, size);
    return bank;
}
