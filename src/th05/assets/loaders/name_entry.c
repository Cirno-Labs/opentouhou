#include "th05/assets/loaders/name_entry.h"

#include "th05/display/video.h"
#include "th05/strings.h"

#include "pc98/translator/pi.h"

#include <string.h>

static RESULT M_LoadBank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    const uint16_t size, const uint16_t count, BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != size || out->height != size || out->count != count
            || out->bits_per_pixel != 4,
        "%s has the wrong cel size or count", name);
    return OK;
}

RESULT NameEntryAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, NAME_ENTRY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pi_LoadFile(files, "op/hi01.pi", allocator, &out->background));
    TranslatorPi_Edits("op/hi01.pi", &out->background);
    FAIL_IF(
        out->background.width != VIDEO_WIDTH
            || out->background.height != VIDEO_HEIGHT,
        "NameEntry background must be 640 by 400");
    MUST(M_LoadBank(files, "op/scnum.bft", allocator, 16, 20, &out->numerals));
    MUST(M_LoadBank(files, "op/sctm0.bft", allocator, 32, 8, &out->clouds));
    MUST(M_LoadBank(files, "op/sctm1.bft", allocator, 16, 4, &out->balls));
    return FontAssets_LoadText(
        font, g_Strings[STRING_NAME_ENTRY_SLOW_NOTICE], allocator,
        &out->slow_notice);
}
