#pragma once

#include "th01/bomb.h"
#include "th01/bonus.h"
#include "th01/bosses/boss.h"
#include "th01/display/draw.h"
#include "th01/invincibility.h"
#include "th01/pellets.h"
#include "th01/shootout_lasers.h"
#include "th01/stage_group.h"

#include "core/text/font_rom.h"
#include "pc98/mdrv.h"

#define GAMEPLAY_SONG_COUNT 18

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
    // Each boss strategy's own assets, indexed by BOSS.
    const void *bosses[BOSS_COUNT];
    BONUS_TOTAL_ASSETS total;
    BONUS_STAGE_ASSETS *bonus;
    PELLET_ASSETS *pellets;
    SHOOTOUT_LASERS_ASSETS *lasers;
    DRAW_TEXT_FONT hud_font;
    DRAW_TEXT_FONT item_font;
    DRAW_TEXT_FONT bonus_font;
    DRAW_TEXT_FONT route_font;
    DRAW_TEXT_FONT menu_font;
    MDRV_MUSIC songs[GAMEPLAY_SONG_COUNT];
    MDRV_EFFECTS effects;
} GAMEPLAY_ASSETS;

// Loads and validates every stage group, boss and music before simulation.
// Retain the allocator group with the assets, also on failure.
RESULT GameplayAssets_Load(
    VFS *vfs, const FONT_ROM *rom, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *out);
