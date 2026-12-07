#pragma once

#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/scripts.h"
#include "th04/background.h"
#include "th04/bomb.h"
#include "th04/bosses/boss.h"
#include "th04/hud.h"
#include "th04/stage_bonus.h"
#include "th04/transition.h"

#include "core/vfs.h"

typedef struct {
    STAGE_SCRIPT script;
    STAGE_MAP map;
    TILE_IMAGES tiles;
    PATTERN_BANK patterns;
    BOSS_ASSETS boss;
    SPRITE_BANK stars;
} GAMEPLAY_STAGE_ASSETS;

typedef struct {
    const TEXT_FONT *font;
    TEXT_GLYPH gaiji[256];
    GFX_COLOR eye_palette[16];
    SPRITE_BANK eyes[5];
    PATTERN_BANK heroes[2];
    PATTERN_BANK death;
    PATTERN_BANK large_patterns;
    PATTERN_BANK small_patterns;
    BOMB_ASSETS bombs[2];
    HUD_ASSETS hud;
    TRANSITION_ASSETS transition;
    STAGE_BONUS_ASSETS bonus;
    GAMEPLAY_STAGE_ASSETS stages[7];
    TILE_IMAGES marisa_stage_one_tiles;
    DEMO_DATA demos[4];
} GAMEPLAY_ASSETS;

// Preloads immutable MAIN resources for both characters, all seven stages,
// all rank-selected eyes and four recorded demo banks.
// Retains raw palette metadata and borrows font until Free. Performs no
// runtime palette import, process initialization or random draws.
// Leaves out empty on failure and releases partial allocations.
RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);

void GameplayAssets_Free(GAMEPLAY_ASSETS *assets, const ALLOCATOR *allocator);
