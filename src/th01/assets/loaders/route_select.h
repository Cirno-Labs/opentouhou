#pragma once

// Loads and checks what the route selection draws: its labels, the cursor
// sprite and the cached Makai and Jigoku groups.

#include "th01/display/text.h"
#include "th01/stage_group.h"

typedef struct {
    const GAME_TEXT_FONT *font;
    const PTN *stage;
    const STAGE_GROUP *makai;
    const STAGE_GROUP *jigoku;
} ROUTE_SELECT_ASSETS;

// Caches the five route labels from rom into allocator.
RESULT RouteSelectAssets_LoadFont(
    const FONT_ROM *rom, const ALLOCATOR *allocator, GAME_TEXT_FONT *out);
RESULT RouteSelectAssets_Validate(const ROUTE_SELECT_ASSETS *assets);
