#pragma once

#include "th01/assets/loaders/data.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/assets/loaders/stage_assets.h"
#include "th01/bomb.h"
#include "th01/bonus.h"
#include "th01/boss.h"
#include "th01/display/draw.h"
#include "th01/invincibility.h"
#include "th01/pellet_pool.h"
#include "th01/shootout_laser_pool.h"

#include "pc98/mdrv.h"

typedef struct {
    STAGE_GROUP groups[STAGE_GROUP_COUNT];
    PI_IMAGE backgrounds[STAGE_GROUP_COUNT];
    PTN stage;
    PTN boss_stage;
    PTN miko;
    BOS miko_ac;
    BOS miko_ac2;
    GRF hud;
    INVINCIBILITY_ASSETS invincibility;
    BOMB_ASSETS bomb;
    // Each opponent's own assets, indexed by BOSS.
    const void *bosses[BOSS_COUNT];
    BONUS_TOTAL_ASSETS total;
    BONUS_STAGE_ASSETS *bonus;
    PELLET_ASSETS *pellets;
    SHOOTOUT_LASERS_ASSETS *lasers;
    FONTS_TEXT hud_font;
    FONTS_TEXT item_font;
    FONTS_TEXT bonus_font;
    FONTS_TEXT route_font;
    FONTS_TEXT menu_font;
    MUSIC_ASSETS music;
    MDRV_EFFECTS effects;
} GAMEPLAY_ASSETS;

// Loads and validates every stage group, boss and music before simulation.
// Retain the allocator group with the assets, also on failure.
RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);
