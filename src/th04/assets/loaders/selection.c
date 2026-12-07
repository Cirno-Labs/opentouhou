#include "th04/assets/loaders/selection.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

static const char *const m_CharacterTitles[2][2] = {
    { "　博麗靈夢（巫女さん） ", "     広範囲攻撃型　    " },
    { " 霧雨魔理沙（魔法使い）", "     攻撃力重視型      " },
};

static const char *const m_ShotTitles[2][2] = {
    { "　  サーチショット　  ", "    ワイドショット    " },
    { "イリュージョンレーザー", "   ラピッドショット   " },
};

RESULT SelectionAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SELECTION_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    SELECTION_ASSETS assets = {};
    MUST(Pictures_Load(files, "op/slb1.pi", allocator, &assets.background));
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Selection background must be 640 by 400");
    for (size_t character = 0; character < 2; character++) {
        for (size_t line = 0; line < 2; line++) {
            MUST(FontAssets_LoadText(
                font, m_CharacterTitles[character][line], allocator,
                &assets.character_titles[character][line]));
            MUST(FontAssets_LoadText(
                font, m_ShotTitles[character][line], allocator,
                &assets.shot_titles[character][line]));
        }
    }
    MUST(FontAssets_LoadText(
        font, "サブウェポンの選択", allocator, &assets.choose));
    MUST(FontAssets_LoadText(font, "☆", allocator, &assets.cleared));
    *out = assets;
    return OK;
}
