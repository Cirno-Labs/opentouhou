#include "th04/assets/loaders/pictures.h"

#include <string.h>

RESULT Pictures_Load(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Pi_Load(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

void Pictures_Free(PI_IMAGE *const image, const ALLOCATOR *const allocator)
{
    if (image->pixels != nullptr) {
        Allocator_Free(
            allocator, image->pixels, (size_t)image->width * image->height);
    }
    memset(image, 0, sizeof(*image));
}

RESULT Pictures_LoadPalette(
    VFS *const files, const char *const path, GFX_COLOR out[16])
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    uint8_t bytes[48];
    const bool size_matches = Reader_Remaining(&reader) == sizeof(bytes);
    Reader_ReadBytes(&reader, bytes, sizeof(bytes));
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(!size_matches, "Palette requires 48 bytes");
    for (size_t i = 0; i < sizeof(bytes); i++) {
        FAIL_IF(bytes[i] > 15, "Palette channel outside four-bit range");
    }
    for (size_t i = 0; i < 16; i++) {
        out[i] = (GFX_COLOR) {
            bytes[i * 3] * 17,
            bytes[i * 3 + 1] * 17,
            bytes[i * 3 + 2] * 17,
            255,
        };
    }
    return OK;
}
