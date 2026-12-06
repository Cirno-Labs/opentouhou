#include "th02/assets/loaders/select.h"

#include "th02/display/video.h"

#include "core/base/utils.h"

static const char *const m_ShotSelectImages[] = {
    "ts1.pi",
    "ts2.pi",
    "ts3.pi",
};

// The descriptions, prompt, Extra note and cleared mark, in field order.
static const char *const m_Shots[] = {
    " 陰陽玉の力を使わない ",
    " 広範囲でかつ機動力に ",
    "　強い高機動力タイプ　",
    " 　靈撃が優れている 　",
    "　 バランスの取れた　 ",
    "　　防御重視タイプ　　",
    " 　陰陽玉の力で戦う   ",
    "　攻撃力が優れている　",
    "　　攻撃重視タイプ　　",
    "靈夢の戦闘スタイルを、下の３つからえらんでね",
    "注）　エキストラステージでは、難易度、プレイヤー、ボム数は変更出来ません",
    "　　　それぞれ、難易度ＥＸＴＲＡ、プレイヤー３人、ボム１個となります    ",
    "  ☆☆ＣＬＥＡＲＥＤ☆☆  ",
};

RESULT SelectAssets_Load(
    VFS *const files, const FONTS_GLYPH_LOADER *const font,
    const ALLOCATOR *const allocator, SELECT_ASSETS *const assets)
{
    MUST(Pictures_LoadPicture(
        files, "tselect.pi", allocator, &assets->background));
    FAIL_IF(
        assets->background.view.width != VIDEO_WIDTH
            || assets->background.view.height != VIDEO_HEIGHT,
        "TSELECT.pi must be 640 by 400 pixels");
    for (size_t i = 0; i < ARRAY_SIZE(m_ShotSelectImages); i++) {
        PICTURE image;
        MUST(Pictures_LoadPicture(
            files, m_ShotSelectImages[i], allocator, &image));
        FAIL_IF(
            image.view.width != 192 || image.view.height != 144,
            "%s must be 192 by 144 pixels", m_ShotSelectImages[i]);
        assets->portraits[i] = image.view;
    }
    FONTS_TEXT *const fields[] = {
        &assets->descriptions[0][0],
        &assets->descriptions[0][1],
        &assets->descriptions[0][2],
        &assets->descriptions[1][0],
        &assets->descriptions[1][1],
        &assets->descriptions[1][2],
        &assets->descriptions[2][0],
        &assets->descriptions[2][1],
        &assets->descriptions[2][2],
        &assets->choose,
        &assets->extra_note[0],
        &assets->extra_note[1],
        &assets->cleared,
    };
    for (size_t i = 0; i < ARRAY_SIZE(fields); i++) {
        MUST(Fonts_LoadText(font, m_Shots[i], allocator, fields[i]));
    }
    return OK;
}
