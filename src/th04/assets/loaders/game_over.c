#include "th04/assets/loaders/game_over.h"

#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/high_scores.h"
#include "th04/hud.h"
#include "th04/items.h"
#include "th04/score.h"
#include "th04/shots.h"
#include "th04/transition.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

RESULT GameOverAssets_Load(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    GAME_OVER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return Fonts_LoadText(font, "  ", allocator, &out->erase);
}

void GameOverAssets_Free(
    GAME_OVER_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    Fonts_FreeText(&assets->erase, allocator);
}
