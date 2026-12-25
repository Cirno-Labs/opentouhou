#include "th02/assets/loaders/high_scores.h"

#include "th02/assets/loaders/pictures.h"
#include "th02/assets/loaders/sprite_assets.h"
#include "th02/strings.h"

#include "core/base/cp932.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "pc98/zun/palette.h"

#include <string.h>

// Reads CP932 for text into a text RAM field, with the zero terminator
// as part of the field when terminated.
static RESULT M_LoadText(
    const char *const text, const bool terminated, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, FONTS_TRAM_TEXT *const out)
{
    char *bytes;
    MUST(Cp932_Encode(text, strlen(text), &bytes));
    const size_t size = strlen(bytes) + (terminated ? 1 : 0);
    READER reader;
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    const RESULT result =
        FontAssets_ReadTramText(&reader, size, font, allocator, out);
    Reader_Close(&reader);
    Mem_Free(bytes);
    return result;
}

static const STRING m_ShotTypes[] = {
    STRING_HIGH_SCORES_SHOT_MOBILITY,
    STRING_HIGH_SCORES_SHOT_DEFENSE,
    STRING_HIGH_SCORES_SHOT_ATTACK,
};

RESULT HighScoresAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, HIGH_SCORES_ASSETS *const assets)
{
    uint8_t colors[16][3];
    Palette_GetDefaultColors(colors);
    READER rgb;
    MUST(Vfs_Open(files, "op_h.rgb", VFS_STREAM, &rgb));
    const RESULT loaded = Pictures_LoadPalette(&rgb, colors);
    Reader_Close(&rgb);
    MUST(loaded);
    for (size_t i = 0; i < 16; i++) {
        assets->palette[i] =
            (GFX_COLOR) { colors[i][0], colors[i][1], colors[i][2], 255 };
    }
    PATTERN_BANK bank;
    MUST(
        SpriteAssets_LoadScoreHeader(files, assets->palette, allocator, &bank));
    memcpy(assets->logo, bank.entries, sizeof(assets->logo));
    // The score view's header. Its zero terminator is part of the field,
    // which reads past zeros.
    const char *const header = g_Strings[STRING_HIGH_SCORES_HEADER];
    MUST(M_LoadText(header, true, font, allocator, &assets->header));
    for (size_t i = 0; i < ARRAY_SIZE(m_ShotTypes); i++) {
        MUST(M_LoadText(
            g_Strings[m_ShotTypes[i]], false, font, allocator,
            &assets->shot_types[i]));
    }
    for (size_t i = 0; i < HIGH_SCORES_DATE_GLYPHS; i++) {
        MUST(FontAssets_LoadTramGlyph(
            font, HIGH_SCORES_DATE_FIRST + i, &assets->dates[i]));
    }
    return OK;
}
