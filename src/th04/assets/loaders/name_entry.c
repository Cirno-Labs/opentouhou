#include "th04/assets/loaders/name_entry.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

static RESULT M_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, NAME_ENTRY_ASSETS *const out)
{
    MUST(Pictures_Load(files, "op/HI01.PI", allocator, &out->background));
    FAIL_IF(
        out->background.width != VIDEO_WIDTH
            || out->background.height != VIDEO_HEIGHT,
        "NameEntry background must be 640 by 400");
    READER reader;
    MUST(Vfs_Open(files, "op/SCNUM2.BFT", VFS_STREAM, &reader));
    const RESULT status = Bfnt_Load(&reader, allocator, &out->numerals);
    Reader_Close(&reader);
    MUST(status);
    FAIL_IF(
        out->numerals.width != 16 || out->numerals.height != 16
            || out->numerals.count != 20 || out->numerals.bits_per_pixel != 4,
        "NameEntry numerals must contain twenty 16 by 16 color images");
    return Fonts_LoadText(
        font, "スローモードでのプレイでは、スコアは記録されません", allocator,
        &out->slow_notice);
}

RESULT NameEntryAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, NAME_ENTRY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT status = M_Load(files, font, allocator, out);
    if (!IS_OK(status)) {
        NameEntryAssets_Free(out, allocator);
    }
    return status;
}

void NameEntryAssets_Free(
    NAME_ENTRY_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    Pictures_Free(&assets->background, allocator);
    if (assets->numerals.pixels != nullptr) {
        Allocator_Free(
            allocator, (void *)assets->numerals.pixels,
            (size_t)assets->numerals.width * assets->numerals.height
                * assets->numerals.count);
    }
    Fonts_FreeText(&assets->slow_notice, allocator);
    memset(assets, 0, sizeof(*assets));
}
