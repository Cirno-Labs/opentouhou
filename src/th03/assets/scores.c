#include "th03/assets/scores.h"

#include "th03/assets/pictures.h"

#include <stdio.h>
#include <string.h>

static const char *const m_Characters[] = {
    "  No Entry! ", "　　靈夢　　", "　　魅魔　　", " 　魔理沙　 ",
    " 　エレン　 ", " 　小兎姫　 ", " 　 カナ    ", " 　理香子   ",
    " 　ちゆり　 ", " 　 夢美　  ",
};

RESULT Scores_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_Load(files, "REGIB.PI", allocator, &out->background));
    FAIL_IF(
        out->background.width != 640 || out->background.height != 400,
        "Invalid score background geometry");
    memcpy(out->palette, out->background.palette, sizeof(out->palette));
    for (size_t rank = 0; rank < 4; rank++) {
        char path[16];
        snprintf(path, sizeof(path), "RFT%zu.CDG", rank);
        READER reader;
        MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
        const RESULT result =
            Sprites_LoadCdg(&reader, allocator, &out->ranks[rank]);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            out->ranks[rank].width != 320 || out->ranks[rank].height != 88
                || out->ranks[rank].count != 1,
            "Invalid score rank picture");
    }
    const char *const paths[] = { "REGI2.BFT", "REGI1.BFT" };
    for (size_t bank = 0; bank < 2; bank++) {
        READER reader;
        MUST(Vfs_Open(files, paths[bank], VFS_STREAM, &reader));
        const RESULT result =
            Bfnt_Load(&reader, allocator, &out->alphabet[bank]);
        Reader_Close(&reader);
        MUST(result);
        const BFNT *const alphabet = &out->alphabet[bank];
        FAIL_IF(
            alphabet->width != 32 || alphabet->height != 32
                || alphabet->first != 0 || alphabet->count != 49
                || alphabet->bits_per_pixel != 4,
            "Invalid score alphabet");
        if (alphabet->has_palette) {
            memcpy(out->palette, alphabet->palette, sizeof(out->palette));
        }
    }
    for (size_t character = 0; character < 10; character++) {
        MUST(Fonts_LoadText(
            font, m_Characters[character], allocator,
            &out->characters[character]));
    }
    return OK;
}
