#include "th04/assets/loaders/title.h"

#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "pc98/translator/pi.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <string.h>

static const char *const m_SlideNames[] = {
    "op/op5b.pi", "op/op4b.pi", "op/op3b.pi",
    "op/op2b.pi", "op/op1b.pi", "op/op0b.pi",
};

RESULT TitleAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator, TITLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    TITLE_ASSETS assets = {};
    for (size_t i = 0; i < ARRAY_SIZE(m_SlideNames); i++) {
        MUST(Pi_LoadFile(files, m_SlideNames[i], allocator, &assets.slides[i]));
        TranslatorPi_Edits(m_SlideNames[i], &assets.slides[i]);
        FAIL_IF(
            assets.slides[i].width != VIDEO_WIDTH
                || assets.slides[i].height != 108,
            "Title slide must be 640 by 108: %s", m_SlideNames[i]);
    }
    MUST(Pi_LoadFile(files, "op/op1.pi", allocator, &assets.background));
    TranslatorPi_Edits("op/op1.pi", &assets.background);
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Title background must be 640 by 400");
    *out = assets;
    return OK;
}
