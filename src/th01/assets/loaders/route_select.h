#pragma once

// Loads and checks what the route selection draws: its labels, the cursor
// sprite and the cached Makai and Jigoku groups.

#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/sprite_assets.h"
#include "th01/assets/loaders/stage_assets.h"
#include "th01/display/draw.h"

typedef struct {
    const DRAW_TEXT_FONT *font;
    const PTN *stage;
    const STAGE_GROUP *makai;
    const STAGE_GROUP *jigoku;
} ROUTE_SELECT_ASSETS;

// Caches the five route labels from font into allocator.
RESULT RouteSelectAssets_LoadFont(
    const TEXT_FONT *font, const ALLOCATOR *allocator, DRAW_TEXT_FONT *out);
RESULT RouteSelectAssets_Validate(const ROUTE_SELECT_ASSETS *assets);
