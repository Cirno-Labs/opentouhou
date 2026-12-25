#include "th03/assets/loaders/title.h"

#include "th03/assets/loaders/pictures.h"

#include "pc98/translator/bfnt.h"

#include <string.h>

static RESULT M_Picture(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    MUST(Pictures_Load(files, name, allocator, out));
    FAIL_IF(
        out->width != 640 || out->height != 400,
        "Invalid title picture dimensions");
    return OK;
}

static RESULT M_Bank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

RESULT TitleAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, TITLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(M_Picture(files, "TL01.PI", allocator, &out->title));
    MUST(M_Picture(files, "TL02.PI", allocator, &out->background));
    MUST(M_Bank(files, "OPWIN.BFT", allocator, &out->window));
    FAIL_IF(
        out->window.width != 16 || out->window.height != 128
            || out->window.count != 3 || out->window.bits_per_pixel != 4,
        "Invalid menu window patterns");
    BFNT gaiji;
    MUST(M_Bank(files, "MIKOFT.BFT", allocator, &gaiji));
    TranslatorBfnt_Edits("MIKOFT.BFT", &gaiji, nullptr);
    MUST(FontAssets_LoadGaiji(&gaiji, out->gaiji));
    MUST(FontAssets_LoadTramGlyph(font, U' ', &out->space));
    return OK;
}
