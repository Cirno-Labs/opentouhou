#include "th04/assets/loaders/scores.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

RESULT ScoresAssets_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    SCORES_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    SCORES_ASSETS assets = {};
    MUST(Pictures_Load(files, "op/hi01.pi", allocator, &assets.background));
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Ranking background must be 640 by 400");
    *out = assets;
    return OK;
}
