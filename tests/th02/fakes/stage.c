#include "tests/th02/fakes/stage.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

STAGE_STATE fake_Stage;
const STAGE_STATE *const g_Stage = &fake_Stage;

void Stage_Init(void)
{
    Fake_Called("Stage_Init");
    memset(&fake_Stage, 0, sizeof(fake_Stage));
}

void Stage_Begin(const uint8_t stage, const bool reduce_effects)
{
    Fake_Called("Stage_Begin");
    fake_Stage.index = stage;
    fake_Stage.reduce_effects = reduce_effects;
}

void Stage_Reset(void)
{
    Fake_Called("Stage_Reset");
    memset(&fake_Stage.world, 0, sizeof(fake_Stage.world));
}

void Stage_SetKeys(const uint16_t keys)
{
    Fake_Called("Stage_SetKeys");
    fake_Stage.world.keys = keys;
}

void Stage_SetSlowdown(const uint8_t frames)
{
    Fake_Called("Stage_SetSlowdown");
    fake_Stage.world.slowdown = frames;
}

void Stage_SetMidbossRow(const int16_t row)
{
    Fake_Called("Stage_SetMidbossRow");
    fake_Stage.world.midboss_row = row;
}

void Stage_RestartFrames(void)
{
    Fake_Called("Stage_RestartFrames");
    fake_Stage.world.frame = 0;
}

void Stage_CountExtraBossFrame(void)
{
    Fake_Called("Stage_CountExtraBossFrame");
    fake_Stage.world.extra_boss_frames++;
}

void Stage_Quit(void)
{
    Fake_Called("Stage_Quit");
    fake_Stage.world.quit = 1;
}

void Stage_ClearQuit(void)
{
    Fake_Called("Stage_ClearQuit");
    fake_Stage.world.quit = 0;
}

void Stage_SetVSyncCount(const uint16_t count)
{
    Fake_Called("Stage_SetVSyncCount");
    fake_Stage.world.vsync_count = count;
}

void Stage_SetMidbossActive(const bool active)
{
    Fake_Called("Stage_SetMidbossActive");
    fake_Stage.world.midboss_active = active;
}

void Stage_AdvanceFrame(void)
{
    Fake_Called("Stage_AdvanceFrame");
    fake_Stage.world.frame++;
}

void Stage_SetProgression(const uint8_t progression)
{
    Fake_Called("Stage_SetProgression");
    fake_Stage.world.progression = progression;
}

void Stage_BeginFlow(const uint8_t stage, const bool reduce_effects)
{
    Fake_Called("Stage_BeginFlow");
}

STAGE_FLOW_RESULT Stage_EnterBoss(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, const TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    Fake_Called("Stage_EnterBoss");
    return (STAGE_FLOW_RESULT)Fake_GetReturn(
        "Stage_EnterBoss", STAGE_FLOW_RUNNING);
}

void Stage_InvalidateBoss(const uint8_t stage, const bool reduce_effects)
{
    Fake_Called("Stage_InvalidateBoss");
}

void Stage_InvalidateEnemies(void)
{
    Fake_Called("Stage_InvalidateEnemies");
}

void Stage_UpdateEffects(void)
{
    Fake_Called("Stage_UpdateEffects");
}

void Stage_UpdateEnemies(
    const STAGE_DATA *const data, const PATTERN_BANK *const patterns,
    const uint8_t rank)
{
    Fake_Called("Stage_UpdateEnemies");
}

STAGE_FLOW_RESULT Stage_UpdateBoss(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    Fake_Called("Stage_UpdateBoss");
    return (STAGE_FLOW_RESULT)Fake_GetReturn(
        "Stage_UpdateBoss", STAGE_FLOW_RUNNING);
}

STAGE_FLOW_RESULT Stage_EndBoss(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, const TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    Fake_Called("Stage_EndBoss");
    return (STAGE_FLOW_RESULT)Fake_GetReturn(
        "Stage_EndBoss", STAGE_FLOW_RUNNING);
}

void Stage_BeginTitle(
    const STAGE_TITLE_ASSETS *const assets, const uint8_t stage,
    const bool demo)
{
    Fake_Called("Stage_BeginTitle");
}

void Stage_RevealTitle(void)
{
    Fake_Called("Stage_RevealTitle");
}

void Stage_UpdateTitle(const uint32_t frame)
{
    Fake_Called("Stage_UpdateTitle");
}

void Stage_UpdateMusicTitle(void)
{
    Fake_Called("Stage_UpdateMusicTitle");
}

void Stage_BeginBossTitle(void)
{
    Fake_Called("Stage_BeginBossTitle");
}
