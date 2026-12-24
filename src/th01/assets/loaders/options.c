#include "th01/assets/loaders/options.h"

#include "th01/assets/loaders/font_assets.h"

RESULT OptionsAssets_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    OPTIONS_ASSETS *const out)
{
    // The code points of the labels, values and track titles of both pages.
    static const char code_points[] =
        " 0123456789ACDEFGHIKLMNOPRSTUYacdefghilnoprstvy"
        "　いくざそでとなのばまもれろアイスリ伝使倒刀剣士天太奇女小巫幽怪方星"
        "時東死永破社神説談逝遠邪鏡風魔．ＡＣＥＩＫＬＭＮＰＱＲＳＴＵＹｉｏｔ"
        "ｕ";
    return FontAssets_LoadGameText(font, code_points, allocator, &out->font);
}
