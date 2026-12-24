#include "th01/assets/loaders/route_select.h"

#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"
#include "th01/orb.h"

// The code points of the five route labels.
static const char m_CodePoints[] =
    "　へ地獄界魔！１ＡＣＤＥＬＮＯＲＳＵａｃｄｅｇｉｌｎｏｒｔｕｘ";

RESULT RouteSelectAssets_LoadFont(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    FONTS_TEXT *const out)
{
    return FontAssets_LoadGameText(font, m_CodePoints, allocator, out);
}

RESULT RouteSelectAssets_Validate(const ROUTE_SELECT_ASSETS *const assets)
{
    FAIL_IF(
        assets->font == nullptr || assets->stage == nullptr
            || assets->makai == nullptr || assets->jigoku == nullptr,
        "Missing route selection assets");
    FAIL_IF(
        assets->stage->pixels == nullptr
            || assets->stage->count <= ORB_FIRST_IMAGE,
        "Missing route cursor sprite");
    FAIL_IF(
        assets->makai->id != 1 || assets->jigoku->id != 2
            || assets->makai->layouts.stages == nullptr
            || assets->jigoku->layouts.stages == nullptr,
        "Missing cached route groups");
    // Every route label uses three-byte UTF-8 fullwidth scalars.
    for (const uint8_t *p = (const uint8_t *)m_CodePoints; *p != 0; p += 3) {
        const uint32_t cp = ((uint32_t)(p[0] & 15) << 12)
            | ((uint32_t)(p[1] & 63) << 6) | (p[2] & 63);
        const TEXT_GLYPH *const glyph = FontAssets_FindGlyph(assets->font, cp);
        FAIL_IF(
            glyph == nullptr || glyph->width != 16,
            "Missing fullwidth route glyph");
    }
    return OK;
}
