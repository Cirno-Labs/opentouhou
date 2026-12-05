#pragma once

#include "th01/display/palette.h"
#include "th01/display/text.h"
#include "th01/player.h"
#include "th01/scene.h"
#include "th01/stage_group.h"
#include "th01/wait.h"

typedef struct {
    const GAME_TEXT_FONT *font;
    const PTN *stage;
    const STAGE_GROUP *makai;
    const STAGE_GROUP *jigoku;
} ROUTE_SELECT_ASSETS;

// Caches the five route labels from rom into allocator.
RESULT RouteSelect_LoadFont(
    const FONT_ROM *rom, const ALLOCATOR *allocator, GAME_TEXT_FONT *out);
RESULT RouteSelect_ValidateAssets(const ROUTE_SELECT_ASSETS *assets);

// Lets the player pick Makai or Jigoku over gameplay after SinGyoku.
extern const SCENE_STRATEGY g_SceneRouteSelect;
