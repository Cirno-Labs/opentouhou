#include "th02/assets/music.h"

#include "tests/th02/fakes/fake.h"

#include "core/io/reader.h"
#include "pc98/pmd_data.h"

#include <string.h>

const char *Music_Path(MUSIC_ID id)
{
    Fake_Called("Music_Path");
    return nullptr;
}

RESULT Music_Load(VFS *files, const ALLOCATOR *allocator, MUSIC_ASSETS *out)
{
    Fake_Called("Music_Load");
    return Fake_GetReturn("Music_Load", 0) != 0
        ? FAIL("Music_Load fake failure")
        : OK;
}

// A bank of 127 one-note effects, the smallest Pmd_Init accepts.
RESULT Music_LoadEffects(
    VFS *files, const ALLOCATOR *allocator, PMD_EFFECTS **out)
{
    Fake_Called("Music_LoadEffects");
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
