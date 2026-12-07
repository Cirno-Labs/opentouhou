#pragma once

#include "th02/assets/loaders/pictures.h"
#include "th02/assets/loaders/scripts.h"
#include "th02/assets/loaders/sprite_assets.h"
#include "th02/display/patterns.h"
#include "th02/display/text.h"
#include "th02/session.h"

#include "core/vfs.h"

typedef struct {
    PATTERN_BANK patterns;
    TEXT_GLYPH gaiji[256];
    POINT_NUMBER_FONT numbers;
    SPARK_IMAGES sparks;
    GFX_COLOR sprite_palette[16];
    bool has_sprite_palette;
    BULLET_IMAGES bullets;
    STAGE_BACKDROP backdrop;
    BONUS_ASSETS bonus;
    STAGE_TITLE_ASSETS titles;
    BOSS_ASSETS bosses;
    PAUSE_ASSETS pause;
    // Each stage's bank: patterns with the stage's sprites appended.
    PATTERN_BANK stage_patterns[STAGE_COUNT];
    STAGE_ASSETS stages[STAGE_COUNT];
    BOMB_ASSETS bombs[SHOT_TYPE_COUNT];
} GAMEPLAY_ASSETS;

// Loads the shared gameplay sprites, the three bombs, the boss banks and
// every stage with its dialogue. The allocator keeps all storage,
// including partial loads.
RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);
