#include "th03/assets/loaders/ending.h"

#include "th03/assets/loaders/pictures.h"

#include "core/base/utils.h"

#include <string.h>

static const char *const m_Names[] = {
    "   博麗　靈夢",  "     魅 魔",      "  霧雨　魔理沙 ",
    "　　エレン",     "    小兎姫",      "カナ・アナベラル",
    "　朝倉　理香子", " 北白河　ちゆり", " 　岡崎　夢美",
};

static const char *const m_Difficulties[] = {
    "   Ｅａｓｙ",
    " Ｎｏｒｍａｌ",
    "   Ｈａｒｄ",
    "Ｌｕｎａｔｉｃ",
};

static const char *const m_Digits[] = {
    "０", "１", "２", "３", "４", "５", "６", "７", "８", "９",
};

// clang-format off
static const char *const m_PicturePaths[] = {
    "STF1.CDG",
    "STF11.CDG",
    "STF3.CDG",
    "STF4.CDG",
    "STF5.CDG",
    "STF6.CDG",
    "STF7.CDG",
    "STF8.CDG",
    "STF9.CDG",
    "STF10.CDG",
    "STF2.CDG",
    "STF12.CDG",
};
// clang-format on

RESULT EndingAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ENDING_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_LoadPalette(files, "EDBK1.RGB", out->palette));
    for (size_t i = 0; i < ARRAY_SIZE(m_PicturePaths); i++) {
        READER reader;
        MUST(Vfs_Open(files, m_PicturePaths[i], VFS_STREAM, &reader));
        const RESULT result =
            SpriteAssets_LoadCdg(&reader, allocator, &out->pictures[i]);
        Reader_Close(&reader);
        MUST(result, "%s", m_PicturePaths[i]);
        FAIL_IF(
            out->pictures[i].count != 1 || out->pictures[i].width > 640
                || out->pictures[i].height > 400,
            "Invalid Staff Roll picture geometry: %s", m_PicturePaths[i]);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Names); i++) {
        MUST(FontAssets_LoadText(font, m_Names[i], allocator, &out->names[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Difficulties); i++) {
        MUST(FontAssets_LoadText(
            font, m_Difficulties[i], allocator, &out->difficulties[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Digits); i++) {
        MUST(FontAssets_LoadGlyph(font, m_Digits[i], &out->digits[i]));
    }
    return FontAssets_LoadGlyph(font, "点", &out->unit);
}
