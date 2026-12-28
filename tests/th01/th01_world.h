#pragma once

#include "tests/th01/th01_session.h"
#include "th01/bomb.h"
#include "th01/boss.h"
#include "th01/display/colors.h"
#include "th01/extend.h"
#include "th01/gameplay.h"
#include "th01/hud.h"
#include "th01/item_pool.h"
#include "th01/miss.h"
#include "th01/missile_pool.h"
#include "th01/orb.h"
#include "th01/particle_pool.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/shootout_laser_pool.h"
#include "th01/shot_pool.h"
#include "th01/stage.h"
#include "th01/stage_bonus.h"
#include "th01/stage_objects.h"

#include "pc98/zun/random.h"

#include <string.h>

// Zeroes the gameplay module state as a world reset does.
static inline void Th01Test_ResetWorld(void)
{
    Player_Init();
    Orb_Init();
    ShotPool_Init();
    PelletPool_Init();
    Colors_Init();
    Colors_SetStage(&(const COLORS) {});
    Boss_Init();
    Random_Seed(0);
    StageObjects_Clear();
    Stage_Init();
    Score_Init();
    ItemPool_Init();
    MissilePool_Init();
    ShootoutLaserPool_Init();
    ParticlePool_Reset();
    Bomb_Init();
    Miss_Init();
    StageObjects_InitGroup();
    StageBonus_Init();
    Extend_Reset(0);
    TestSession_Edit()->resident_lives = 0;
    TestSession_Edit()->lives = 0;
    TestSession_Edit()->high_score = 0;
    TestSession_Edit()->point_value = 0;
    TestSession_Edit()->stage_id = 0;
    Hud_Reset();
    Hud_ResetHp();
}

// Instantiates stage stage_id of data in storage from StageObjects_Prepare,
// through a group that holds data alone.
static inline void Th01Test_BeginStage(
    const STAGE_DATA *const data, const int16_t stage_id,
    const bool first_in_group, const PTN *const sprites)
{
    static STAGE_GROUP group;
    group = (STAGE_GROUP) { .layouts = *data };
    StageObjects_ActivateGroup(&group);
    StageObjects_BeginGroupStage(stage_id, first_in_group, sprites);
}
