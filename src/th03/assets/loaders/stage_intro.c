#include "th03/assets/loaders/stage_intro.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/strings.h"

#include <stdio.h>
#include <string.h>

static const STRING m_Titles[9] = {
    STRING_STAGE_INTRO_TITLE_REIMU,    STRING_STAGE_INTRO_TITLE_MIMA,
    STRING_STAGE_INTRO_TITLE_MARISA,   STRING_STAGE_INTRO_TITLE_ELLEN,
    STRING_STAGE_INTRO_TITLE_KOTOHIME, STRING_STAGE_INTRO_TITLE_KANA,
    STRING_STAGE_INTRO_TITLE_RIKAKO,   STRING_STAGE_INTRO_TITLE_CHIYURI,
    STRING_STAGE_INTRO_TITLE_YUMEMI,
};

static const STRING m_SecondTitles[9] = {
    STRING_STAGE_INTRO_TITLE2_REIMU,    STRING_STAGE_INTRO_TITLE2_MIMA,
    STRING_STAGE_INTRO_TITLE2_MARISA,   STRING_STAGE_INTRO_TITLE2_ELLEN,
    STRING_STAGE_INTRO_TITLE2_KOTOHIME, STRING_STAGE_INTRO_TITLE2_KANA,
    STRING_STAGE_INTRO_TITLE2_RIKAKO,   STRING_STAGE_INTRO_TITLE2_CHIYURI,
    STRING_STAGE_INTRO_TITLE2_YUMEMI,
};

static const STRING m_Names[9] = {
    STRING_STAGE_INTRO_NAME_REIMU,    STRING_STAGE_INTRO_NAME_MIMA,
    STRING_STAGE_INTRO_NAME_MARISA,   STRING_STAGE_INTRO_NAME_ELLEN,
    STRING_STAGE_INTRO_NAME_KOTOHIME, STRING_STAGE_INTRO_NAME_KANA,
    STRING_STAGE_INTRO_NAME_RIKAKO,   STRING_STAGE_INTRO_NAME_CHIYURI,
    STRING_STAGE_INTRO_NAME_YUMEMI,
};

static RESULT M_Picture(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const int32_t width, const int32_t height, PI_IMAGE *const out)
{
    MUST(Pictures_Load(files, path, allocator, out));
    FAIL_IF(
        out->width != width || out->height != height,
        "Invalid stage-intro picture geometry: %s", path);
    return OK;
}

RESULT StageIntroAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, STAGE_INTRO_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t i = 0; i < 6; i++) {
        char path[16];
        snprintf(path, sizeof(path), "STNX%u.PI", (unsigned)i);
        MUST(M_Picture(
            files, path, allocator, 640, i == 0 ? 400 : 96,
            &out->backgrounds[i]));
    }
    for (size_t i = 0; i < 5; i++) {
        char path[16];
        snprintf(path, sizeof(path), "ENEMY%02u.PI", (unsigned)i);
        MUST(M_Picture(files, path, allocator, 640, 192, &out->enemies[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "ST.CD2", VFS_STREAM, &reader));
    const RESULT result =
        SpriteAssets_LoadCdg(&reader, allocator, &out->numbers);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->numbers.width != 32 || out->numbers.height != 34
            || out->numbers.count != 10,
        "Invalid stage-number sprites");
    for (size_t i = 0; i < 9; i++) {
        const char *const title = g_Strings[m_Titles[i]];
        const char *const second = g_Strings[m_SecondTitles[i]];
        const char *const name = g_Strings[m_Names[i]];
        MUST(FontAssets_LoadText(font, title, allocator, &out->titles[i]));
        MUST(FontAssets_LoadText(
            font, second, allocator, &out->second_titles[i]));
        out->two_rows |= second[0] != '\0';
        MUST(FontAssets_LoadText(font, name, allocator, &out->names[i]));
    }
    return OK;
}
