#include "th03/assets/selection.h"

#include <stdio.h>
#include <string.h>

static RESULT M_Sprites(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const uint16_t width, const uint16_t height, const uint16_t count,
    SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Sprites_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != width || out->height != height || out->count != count,
        "Invalid selection sprite geometry: %s", path);
    return OK;
}

RESULT Selection_LoadAssets(
    VFS *const files, const ALLOCATOR *const allocator,
    SELECTION_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    MUST(Vfs_Open(files, "TLSL.RGB", VFS_STREAM, &reader));
    for (size_t i = 0; i < 16; i++) {
        const uint8_t red = Reader_ReadU8(&reader);
        const uint8_t green = Reader_ReadU8(&reader);
        const uint8_t blue = Reader_ReadU8(&reader);
        out->palette[i] = (GFX_COLOR) { (uint8_t)(red | (red << 4)),
                                        (uint8_t)(green | (green << 4)),
                                        (uint8_t)(blue | (blue << 4)), 255 };
    }
    RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(result);
    MUST(Vfs_Open(files, "CHNAME.BFT", VFS_STREAM, &reader));
    result = Bfnt_Load(&reader, allocator, &out->names);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->names.width != 64 || out->names.height != 16
            || out->names.count != 18 || out->names.bits_per_pixel != 4,
        "Invalid selection name patterns");
    for (size_t i = 0; i < 9; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02uSL.CD2", (unsigned)i * 2);
        MUST(
            M_Sprites(files, path, allocator, 192, 192, 2, &out->portraits[i]));
    }
    MUST(M_Sprites(files, "99SL.CDG", allocator, 192, 192, 1, &out->question));
    MUST(M_Sprites(files, "SLWIN.CDG", allocator, 128, 64, 1, &out->stats));
    MUST(M_Sprites(files, "SLEX.CDG", allocator, 64, 64, 1, &out->extra));
    MUST(M_Sprites(files, "SLEX.CD2", allocator, 32, 44, 9, &out->extras));
    return OK;
}
