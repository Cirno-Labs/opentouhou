#include "th03/assets/loaders/high_scores.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/settings.h"
#include "th03/strings.h"

#include <stdio.h>
#include <string.h>

static const STRING m_Characters[] = {
    STRING_HIGH_SCORES_NO_ENTRY,          STRING_HIGH_SCORES_CHARACTER_REIMU,
    STRING_HIGH_SCORES_CHARACTER_MIMA,    STRING_HIGH_SCORES_CHARACTER_MARISA,
    STRING_HIGH_SCORES_CHARACTER_ELLEN,   STRING_HIGH_SCORES_CHARACTER_KOTOHIME,
    STRING_HIGH_SCORES_CHARACTER_KANA,    STRING_HIGH_SCORES_CHARACTER_RIKAKO,
    STRING_HIGH_SCORES_CHARACTER_CHIYURI, STRING_HIGH_SCORES_CHARACTER_YUMEMI,
};

RESULT HighScoresAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, HIGH_SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_Load(files, "REGIB.PI", allocator, &out->background));
    FAIL_IF(
        out->background.width != 640 || out->background.height != 400,
        "Invalid score background geometry");
    memcpy(out->palette, out->background.palette, sizeof(out->palette));
    for (size_t difficulty = 0; difficulty < DIFFICULTY_COUNT; difficulty++) {
        char path[16];
        snprintf(path, sizeof(path), "RFT%zu.CDG", difficulty);
        READER reader;
        MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
        const RESULT result = SpriteAssets_LoadCdg(
            &reader, allocator, &out->difficulties[difficulty]);
        Reader_Close(&reader);
        MUST(result);
        FAIL_IF(
            out->difficulties[difficulty].width != 320
                || out->difficulties[difficulty].height != 88
                || out->difficulties[difficulty].count != 1,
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
        const char *const name = g_Strings[m_Characters[character]];
        MUST(FontAssets_LoadText(
            font, name, allocator, &out->characters[character]));
    }
    return OK;
}
