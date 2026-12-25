#include "th03/assets/loaders/ending.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/strings.h"

#include "core/base/utils.h"

#include <string.h>

static const STRING m_Names[] = {
    STRING_ENDING_NAME_REIMU,    STRING_ENDING_NAME_MIMA,
    STRING_ENDING_NAME_MARISA,   STRING_ENDING_NAME_ELLEN,
    STRING_ENDING_NAME_KOTOHIME, STRING_ENDING_NAME_KANA,
    STRING_ENDING_NAME_RIKAKO,   STRING_ENDING_NAME_CHIYURI,
    STRING_ENDING_NAME_YUMEMI,
};

static const STRING m_Difficulties[] = {
    STRING_ENDING_DIFFICULTY_EASY,
    STRING_ENDING_DIFFICULTY_NORMAL,
    STRING_ENDING_DIFFICULTY_HARD,
    STRING_ENDING_DIFFICULTY_LUNATIC,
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
        SpriteAssets_PasteCdg(
            m_PicturePaths[i], &out->pictures[i], out->palette);
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Names); i++) {
        const char *const name = g_Strings[m_Names[i]];
        MUST(FontAssets_LoadText(font, name, allocator, &out->names[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Difficulties); i++) {
        const char *const difficulty = g_Strings[m_Difficulties[i]];
        MUST(FontAssets_LoadText(
            font, difficulty, allocator, &out->difficulties[i]));
    }
    for (size_t i = 0; i < ARRAY_SIZE(m_Digits); i++) {
        MUST(FontAssets_LoadGlyph(font, m_Digits[i], &out->digits[i]));
    }
    return FontAssets_LoadGlyph(font, "点", &out->unit);
}
