#include "th05/assets/loaders/title.h"

#include "th05/display/video.h"

#include "core/base/assert.h"
#include "pc98/translator/pi.h"

#include <string.h>

static const char *const m_SlideNames[] = {
    "op/op2a.pi", "op/op2b.pi", "op/op2c.pi", "op/op2d.pi",
    "op/op2e.pi", "op/op2f.pi", "op/op2g.pi", "op/op2h.pi",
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
                || assets.slides[i].height > VIDEO_HEIGHT,
            "Title cel must be 640 wide: %s", m_SlideNames[i]);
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
