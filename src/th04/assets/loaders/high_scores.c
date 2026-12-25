#include "th04/assets/loaders/high_scores.h"

#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"

#include "core/base/assert.h"
#include "pc98/translator/pi.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <string.h>

RESULT HighScoresAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    HIGH_SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    HIGH_SCORES_ASSETS assets = {};
    MUST(Pi_LoadFile(files, "op/hi01.pi", allocator, &assets.background));
    TranslatorPi_Edits("op/hi01.pi", &assets.background);
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Ranking background must be 640 by 400");
    *out = assets;
    return OK;
}
