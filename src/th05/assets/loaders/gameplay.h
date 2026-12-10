#pragma once

#include "th05/assets/loaders/font_assets.h"
#include "th05/assets/loaders/scripts.h"
#include "th05/assets/loaders/sprite_assets.h"
#include "th05/bomb.h"
#include "th05/boss.h"
#include "th05/curve_bullets.h"
#include "th05/hud.h"
#include "th05/stage_bonus.h"
#include "th05/transition.h"

#include "core/vfs.h"

// Global pattern numbers of MAIN's banks, in the original's load order.
enum {
    GAMEPLAY_HERO_FIRST = 0,
    GAMEPLAY_DEATH_FIRST = 3,
    GAMEPLAY_LARGE_FIRST = 4,
    GAMEPLAY_SMALL_FIRST = 20,
    GAMEPLAY_SHARED_FIRST = 36,
    GAMEPLAY_BOMB_FIRST = 179,
    GAMEPLAY_STAGE_FIRST = 180,
};

// One stage's script, map, titles, tiles, patterns and boss files. Stage 6
// has no tiles of its own; tiles.count is 0 there.
typedef struct {
    STAGE_SCRIPT script;
    STAGE_MAP map;
    TRANSITION_TITLES titles;
    TILE_IMAGES tiles;
    BFNT_PATTERN_BANK patterns;
    BOSS_ASSETS boss;
} GAMEPLAY_STAGE_ASSETS;

typedef struct {
    const TEXT_FONT *font;
    TEXT_GLYPH gaiji[256];
    GFX_COLOR eye_palette[16];
    SPRITE_BANK eye;
    BFNT_PATTERN_BANK heroes[CHARACTER_COUNT];
    BFNT_PATTERN_BANK death;
    BFNT_PATTERN_BANK large_patterns;
    // Each character's 16 shot images, then the 143 shared ones.
    BFNT_PATTERN_BANK small_patterns[CHARACTER_COUNT];
    // ST06_16.BFT, which replaces the 143 shared ones for the Extra fight.
    BFNT_PATTERN_BANK extra_patterns;
    BFNT_PATTERN_BANK bomb_patterns[2];
    BOMB_ASSETS bombs[CHARACTER_COUNT];
    CURVE_BULLET_SPRITES curve_bullets;
    HUD_ASSETS hud;
    TRANSITION_ASSETS transition;
    STAGE_BONUS_ASSETS bonus;
    GAMEPLAY_STAGE_ASSETS stages[STAGE_EXTRA + 1];
    // The four stage demos, then the first half of the Extra demo.
    DEMO_DATA demos[SESSION_DEMO_COUNT];
    // The Extra demo's second half, which replaces its first at the boss.
    DEMO_DATA extra_demo_end;
} GAMEPLAY_ASSETS;

// Preloads immutable MAIN resources for all four characters and seven
// stages, and the demos. Converts global patterns 12..171 into tiny
// packets as the original does, and ST06_16.BFT's first 136 as its
// 36..171. Retains raw palette metadata and borrows font. The allocator
// keeps all storage, including partial loads.
RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);
