#include "th02/assets/loaders/data.h"

#include "tests/th02/fakes/fake.h"

#include "core/io/reader.h"
#include "pc98/pmd/data.h"

#include <string.h>

RESULT Data_MountArchive(VFS *files)
{
    Fake_Called("Data_MountArchive");
    return Fake_GetReturn("Data_MountArchive", 0) != 0
        ? FAIL("Data_MountArchive fake failure")
        : OK;
}

RESULT Data_LoadDemos(VFS *files, DEMO_RECORD out[3])
{
    Fake_Called("Data_LoadDemos");
    return Fake_GetReturn("Data_LoadDemos", 0) != 0
        ? FAIL("Data_LoadDemos fake failure")
        : OK;
}

RESULT Data_LoadMusic(VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out)
{
    Fake_Called("Data_LoadMusic");
    return Fake_GetReturn("Data_LoadMusic", 0) != 0
        ? FAIL("Data_LoadMusic fake failure")
        : OK;
}

RESULT Data_LoadMidi(VFS *files, const ALLOCATOR *allocator, MIDI_ASSETS *out)
{
    Fake_Called("Data_LoadMidi");
    *out = (MIDI_ASSETS) {};
    return Fake_GetReturn("Data_LoadMidi", 0) != 0
        ? FAIL("Data_LoadMidi fake failure")
        : OK;
}

void Data_FreeMidi(MIDI_ASSETS *assets)
{
    Fake_Called("Data_FreeMidi");
}

// A bank of 127 one-note effects, the smallest Pmd_Create accepts.
RESULT Data_LoadEffects(
    VFS *files, const ALLOCATOR *allocator, PMD_EFFECTS **out)
{
    Fake_Called("Data_LoadEffects");
    uint8_t bytes[256 + 127 * 7 + 28] = {};
    for (uint16_t id = 0; id < 127; id++) {
        const uint16_t offset = (uint16_t)(256 + id * 7);
        bytes[id * 2] = (uint8_t)offset;
        bytes[id * 2 + 1] = (uint8_t)(offset >> 8);
        const uint8_t code[] = {
            0xff, 0,    0xfd, 127, (uint8_t)(((2 + id / 12) << 4) | (id % 12)),
            255,  0x80,
        };
        memcpy(bytes + offset, code, sizeof(code));
    }
    const uint16_t instrument = 256 + 127 * 7;
    bytes[254] = (uint8_t)instrument;
    bytes[255] = (uint8_t)(instrument >> 8);
    memset(bytes + instrument + 1, 1, 4);
    memset(bytes + instrument + 9, 31, 4);
    memset(bytes + instrument + 21, 15, 4);
    bytes[instrument + 25] = 7;
    bytes[instrument + 27] = 0xff;
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    const RESULT loaded = PmdData_LoadEffects(&reader, allocator, out);
    Reader_Close(&reader);
    return loaded;
}
