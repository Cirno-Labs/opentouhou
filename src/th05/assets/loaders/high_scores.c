#include "th05/assets/loaders/high_scores.h"

#include "th05/display/video.h"

#include "pc98/translator/pi.h"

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
