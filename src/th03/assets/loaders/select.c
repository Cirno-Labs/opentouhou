#include "th03/assets/loaders/select.h"

#include "th03/assets/loaders/pictures.h"

#include "pc98/translator/bfnt.h"

#include <stdio.h>
#include <string.h>

static RESULT M_Sprites(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const uint16_t width, const uint16_t height, const uint16_t count,
    SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = SpriteAssets_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != width || out->height != height || out->count != count,
        "Invalid select sprite geometry: %s", path);
    return OK;
}

RESULT SelectAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    SELECT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    READER reader;
    MUST(Pictures_LoadPalette(files, "TLSL.RGB", out->palette));
    MUST(Vfs_Open(files, "CHNAME.BFT", VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, &out->names);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->names.width != 64 || out->names.height != 16
            || out->names.count != 18 || out->names.bits_per_pixel != 4,
        "Invalid select name patterns");
    TranslatorBfnt_Edits("CHNAME.BFT", &out->names, out->palette);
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
