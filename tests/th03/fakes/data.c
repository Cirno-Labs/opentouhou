#include "tests/th03/fakes/data.h"

#include "th03/assets/data.h"

#include "core/io/reader.h"

#include <string.h>

bool fake_DataFailure;

RESULT Data_MountArchives(VFS *const files)
{
    FAIL_IF(fake_DataFailure, "Invalid TH03 archive");
    return OK;
}

bool fake_MusicFailure;

RESULT Data_LoadMusic(
    VFS *const files, const ALLOCATOR *const allocator, MUSIC_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(fake_MusicFailure, "Invalid PMD song");
    uint8_t bytes[291] = {};
    for (size_t i = 0; i < PMD_EFFECT_COUNT; i++) {
        bytes[i * 2 + 1] = 1;
    }
    bytes[254] = 7;
    bytes[255] = 1;
    const uint8_t code[] = { 0xff, 0, 0xfd, 127, 0x40, 255, 0x80 };
    memcpy(bytes + 256, code, sizeof(code));
    memset(bytes + 264, 1, 4);
    memset(bytes + 272, 31, 4);
    memset(bytes + 284, 15, 4);
    bytes[288] = 7;
    bytes[290] = 0xff;
    READER reader;
    Reader_OpenBuffer(&reader, bytes, sizeof(bytes), nullptr);
    const RESULT result =
        PmdData_LoadEffects(&reader, allocator, &out->effects);
    Reader_Close(&reader);
    return result;
}
