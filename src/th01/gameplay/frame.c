#include "th01/gameplay/frame.h"

#include "th01/audio.h"
#include "th01/bosses/entity.h"
#include "th01/bosses/strategy.h"
#include "th01/display/tram.h"
#include "th01/extend.h"
#include "th01/gameplay/life.h"
#include "th01/gameplay/state.h"
#include "th01/hud_hp.h"
#include "th01/items.h"
#include "th01/miss.h"
#include "th01/missiles.h"
#include "th01/particles.h"
#include "th01/rng.h"
#include "th01/stage.h"
#include "th01/stage_objects.h"

#include "core/base/assert.h"
#include "pc98/zun/master_rng.h"

#include <string.h>

static void M_Run(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    while (Gameplay_StepLife(raw, host_tick)) {}
}

void Gameplay_Init(
    const ALLOCATOR *const allocator, const GAMEPLAY_ASSETS *const assets)
{
    g_GameplayAssets = assets;
    memset(&g_Gameplay, 0, sizeof(g_Gameplay));
    Stage_Leave();
    g_Gameplay.wait_for_shot = true;
    Gameplay_BeginStage();
    StageObjects_Prepare(allocator);
    Hud_Init(allocator);
    HudHp_Init(allocator);
    Tram_Init(allocator);
    Palette_Init(&g_Palette);
    Hud_Load(&assets->hud, Gameplay_StageSprites(), &assets->hud_font);
}

void Gameplay_Reset(void)
{
    memset(&g_Gameplay, 0, sizeof(g_Gameplay));
    Stage_Leave();
    g_Gameplay.wait_for_shot = true;
    Gameplay_BeginStage();
    Palette_Init(&g_Palette);
    memset(&g_StagePalette, 0, sizeof(g_StagePalette));
    Boss_Init();
    Player_Init();
    Orb_Init();
    Shots_Init();
    Pellets_Init();
    StageObjects_Clear();
    Stage_Init();
    StageOrb_Init();
    Items_Init();
    Missiles_Init();
    ShootoutLasers_Init();
    Particles_Reset();
    Bomb_Init();
    Miss_Init();
    StageGroup_Init();
    Bonus_Init();
    Hud_Reset();
    HudHp_Reset();
    Input_Init();
    StageTimer_Init();
    Wait_BeginProgram();
    Tram_Clear();
    Tram_SetVisible(true);
    BossEntity_Init();
    for (BOSS boss = BOSS_SINGYOKU; boss < BOSS_COUNT; boss++) {
        BossStrategy_Get(boss)->init();
    }
    Session_ShowTableHighScore();
    Player_SetBombs(g_Session->bombs);
    Player_Center();
    Pellets_SetSpeed(g_Session->pellet_speed);
    Session_StoreResidentLives();
    Extend_Reset(g_Session->score);
    Rng_Seed(g_Session->frame_rand);
    Stage_BeginRun(g_Session->score, (uint8_t)(MasterRng_Next(&g_Rng) % 60));
    g_Gameplay.boss_stage = g_Session->stage_id % 5 == 4;
    StageGroup_Activate(&g_GameplayAssets->groups[Session_GetStageGroup()]);
    Video_SelectDrawingPage(0);
    Video_SelectVisiblePage(0);
    Video_SetScroll(0);
    Video_Clear(0);
    Hud_Load(
        &g_GameplayAssets->hud, Gameplay_StageSprites(),
        &g_GameplayAssets->hud_font);
}

void Gameplay_Begin(
    const bool keep_music, const INPUT_SAMPLE *const raw,
    const uint64_t host_tick)
{
    Gameplay_Reset();
    if (keep_music) {
        g_Gameplay.bgm_started = true;
    } else {
        Audio_LoadSong(11);
        Audio_StartSong();
    }
    M_Run(raw, host_tick);
}

void Gameplay_Update(const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    M_Run(raw, host_tick);
}

void Gameplay_Close(void)
{
    memset(&g_Gameplay, 0, sizeof(g_Gameplay));
    Stage_Leave();
    g_GameplayAssets = nullptr;
}
