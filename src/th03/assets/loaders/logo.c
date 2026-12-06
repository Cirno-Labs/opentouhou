#include "th03/assets/loaders/logo.h"

RESULT LogoAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator, BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, "TOUHOU.DAT", VFS_STREAM, &reader), "TOUHOU.DAT");
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != 64 || out->height != 16 || out->count != 16
            || !out->has_palette || out->bits_per_pixel != 4,
        "TOUHOU.DAT must contain sixteen 64 by 16 logo sprites");
    return OK;
}
