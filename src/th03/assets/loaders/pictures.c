#include "th03/assets/loaders/pictures.h"

#include "pc98/translator/pi.h"

#include <string.h>

RESULT Pictures_Load(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Pi_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result, "%s", path);
    TranslatorPi_Edits(path, out);
    return OK;
}

RESULT Pictures_LoadPalette(
    VFS *const files, const char *const path, GFX_COLOR out[16])
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    GFX_COLOR colors[16];
    for (size_t i = 0; i < 16; i++) {
        const uint8_t red = Reader_ReadU8(&reader);
        const uint8_t green = Reader_ReadU8(&reader);
        const uint8_t blue = Reader_ReadU8(&reader);
        colors[i] = (GFX_COLOR) {
            (uint8_t)(red | (red << 4)),
            (uint8_t)(green | (green << 4)),
            (uint8_t)(blue | (blue << 4)),
            255,
        };
    }
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(result);
    memcpy(out, colors, sizeof(colors));
    return OK;
}
