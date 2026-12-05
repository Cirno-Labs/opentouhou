#pragma once

#include "tests/th01/th01_session.h"
#include "th01/bomb.h"
#include "th01/bonus.h"
#include "th01/boss.h"
#include "th01/extend.h"
#include "th01/game_manager.h"
#include "th01/hud.h"
#include "th01/hud_hp.h"
#include "th01/items.h"
#include "th01/miss.h"
#include "th01/missiles.h"
#include "th01/orb.h"
#include "th01/palette.h"
#include "th01/particles.h"
#include "th01/pellets.h"
#include "th01/player.h"
#include "th01/rng.h"
#include "th01/session.h"
#include "th01/shootout_lasers.h"
#include "th01/shots.h"
#include "th01/stage.h"
#include "th01/stage_group.h"
#include "th01/stage_objects.h"

#include <string.h>

// Zeroes the gameplay module state as a world reset does.
static inline void Th01Test_ResetWorld(void)
{
    Player_Init();
    Orb_Init();
    Shots_Init();
    Pellets_Init();
    Palette_Init(&g_Palette);
    memset(&g_StagePalette, 0, sizeof(g_StagePalette));
    Boss_Init();
    g_Rng = 0;
    StageObjects_Clear();
    memset(&g_Stage, 0, sizeof(g_Stage));
    g_Stage.first_stage = true;
    StageOrb_Init();
    Items_Init();
    Missiles_Init();
    ShootoutLasers_Init();
    Particles_Reset();
    Bomb_Init();
    Miss_Init();
    StageGroup_Init();
    Bonus_Init();
    Extend_Reset(0);
    TestSession_Edit()->resident_lives = 0;
    TestSession_Edit()->lives = 0;
    TestSession_Edit()->high_score = 0;
    TestSession_Edit()->point_value = 0;
    TestSession_Edit()->stage_id = 0;
    Hud_Reset();
    HudHp_Reset();
}
