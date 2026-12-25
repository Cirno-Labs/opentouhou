#include "th04/assets/loaders/select.h"

#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/strings.h"

#include "core/base/assert.h"
#include "pc98/translator/pi.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <string.h>

static const STRING m_CharacterTitles[2][2] = {
    { STRING_SELECT_REIMU_TITLE, STRING_SELECT_REIMU_TYPE },
    { STRING_SELECT_MARISA_TITLE, STRING_SELECT_MARISA_TYPE },
};

static const STRING m_ShotTitles[2][2] = {
    { STRING_SELECT_REIMU_SHOT_A, STRING_SELECT_REIMU_SHOT_B },
    { STRING_SELECT_MARISA_SHOT_A, STRING_SELECT_MARISA_SHOT_B },
};

RESULT SelectAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SELECT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    SELECT_ASSETS assets = {};
    MUST(Pi_LoadFile(files, "op/slb1.pi", allocator, &assets.background));
    TranslatorPi_Edits("op/slb1.pi", &assets.background);
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Selection background must be 640 by 400");
    for (size_t character = 0; character < 2; character++) {
        for (size_t line = 0; line < 2; line++) {
            MUST(FontAssets_LoadText(
                font, g_Strings[m_CharacterTitles[character][line]], allocator,
                &assets.character_titles[character][line]));
            MUST(FontAssets_LoadText(
                font, g_Strings[m_ShotTitles[character][line]], allocator,
                &assets.shot_titles[character][line]));
        }
    }
    MUST(FontAssets_LoadText(
        font, g_Strings[STRING_SELECT_PROMPT], allocator, &assets.choose));
    MUST(FontAssets_LoadText(
        font, g_Strings[STRING_SELECT_CLEARED], allocator, &assets.cleared));
    *out = assets;
    return OK;
}
