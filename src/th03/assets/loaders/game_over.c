#include "th03/assets/loaders/game_over.h"

#include "th03/assets/loaders/pictures.h"

#include <string.h>

RESULT GameOverAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAME_OVER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_Load(files, "CONTI.PI", allocator, &out->continuing));
    MUST(Pictures_Load(files, "OVER.PI", allocator, &out->over));
    FAIL_IF(
        out->continuing.width != 640 || out->continuing.height != 400
            || out->over.width != 640 || out->over.height != 400,
        "Invalid continue background geometry");
    READER reader;
    MUST(Vfs_Open(files, "CONTI.CD2", VFS_STREAM, &reader));
    const RESULT result =
        SpriteAssets_LoadCdg(&reader, allocator, &out->choices);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->choices.width != 96 || out->choices.height != 41
            || out->choices.count != 4,
        "Invalid continue choices geometry");
    for (uint8_t digit = 0; digit < 4; digit++) {
        const char text[2] = { (char)('0' + digit), '\0' };
        MUST(FontAssets_LoadGlyph(font, text, &out->digits[digit]));
    }
    return OK;
}
