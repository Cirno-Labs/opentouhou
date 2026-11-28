#include "tests/th02/fakes/boss.h"

#include "tests/th02/fakes/fake.h"

#include <string.h>

BOSS_STATE fake_Boss;

static BOSS_STRATEGY m_Strategy;

void Boss_Init(BOSS_STATE *const boss)
{
    Fake_Called("Boss_Init");
    memset(boss, 0, sizeof(*boss));
}

void Boss_BeginStage(BOSS_STATE *const boss)
{
    Fake_Called("Boss_BeginStage");
    memset(boss, 0, sizeof(*boss));
}

void Boss_ResetDamage(int16_t *const damage, const int16_t threshold)
{
    Fake_Called("Boss_ResetDamage");
    *damage = threshold;
}

int16_t Boss_Hit(
    int16_t *const total, const int16_t left, const int16_t top,
    const int16_t width, const int16_t height, const int16_t multiplier,
    const uint8_t bomb_frame_mask)
{
    Fake_Called("Boss_Hit");
    const int16_t hit = (int16_t)Fake_GetReturn("Boss_Hit", 0);
    *total = (int16_t)(*total + hit);
    return hit;
}

void Boss_SelectPatterns(
    PATTERN_BANK *const target, const PATTERN_BANK *const bank,
    const GFX_COLOR *const palette)
{
    Fake_Called("Boss_SelectPatterns");
}

void Boss_DrawPlayer(const PATTERN_BANK *const patterns)
{
    Fake_Called("Boss_DrawPlayer");
}

void Boss_DrawBorder(const PATTERN_BANK *const patterns)
{
    Fake_Called("Boss_DrawBorder");
}

void Boss_DrawSummon(const PATTERN_BANK *const patterns)
{
    Fake_Called("Boss_DrawSummon");
}

void Boss_DrawFlash(
    const PATTERN_BANK *const patterns, const int16_t sprite,
    const ENTITY_POINT position, const uint8_t parts, const uint8_t height)
{
    Fake_Called("Boss_DrawFlash");
}

void Boss_DrawExplosion(
    const PATTERN_BANK *const patterns, const uint8_t angle,
    const int16_t center_x, const int16_t center_y, const int16_t frame)
{
    Fake_Called("Boss_DrawExplosion");
}

const BOSS_STATE *Boss_State(void)
{
    return &fake_Boss;
}

void Boss_InitFight(void)
{
    Fake_Called("Boss_InitFight");
}

void Boss_BeginFightStage(void)
{
    Fake_Called("Boss_BeginFightStage");
}

bool Boss_BeginFight(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, const TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    Fake_Called("Boss_BeginFight");
    return Fake_GetReturn("Boss_BeginFight", 1) != 0;
}

void Boss_InvalidateFight(const uint8_t stage, const bool reduce_effects)
{
    Fake_Called("Boss_InvalidateFight");
}

BOSS_RESULT Boss_Update(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    Fake_Called("Boss_Update");
    return (BOSS_RESULT)Fake_GetReturn("Boss_Update", BOSS_RUNNING);
}

bool Boss_EndFight(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, const TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    Fake_Called("Boss_EndFight");
    return Fake_GetReturn("Boss_EndFight", 1) != 0;
}

bool Boss_HasMidboss(const uint8_t stage)
{
    Fake_Called("Boss_HasMidboss");
    return Fake_GetReturn("Boss_HasMidboss", 0) != 0;
}

bool Boss_InvalidateMidboss(const uint8_t stage)
{
    Fake_Called("Boss_InvalidateMidboss");
    return Fake_GetReturn("Boss_InvalidateMidboss", 0) != 0;
}

void Boss_UpdateMidboss(
    const PATTERN_BANK *const patterns, const uint8_t stage, const uint8_t rank)
{
    Fake_Called("Boss_UpdateMidboss");
}

void Boss_BeginTalkStage(void)
{
    Fake_Called("Boss_BeginTalkStage");
}

bool Boss_PrepareTalk(const PATTERN_BANK *const patterns)
{
    Fake_Called("Boss_PrepareTalk");
    return Fake_GetReturn("Boss_PrepareTalk", 1) != 0;
}

bool Boss_UpdateTalk(
    BOSS_STATE *const boss, PATTERN_BANK *const patterns,
    const BOSS_ASSETS *const assets, const BOSS_MUSIC *const music,
    const TH02_SESSION *const session, const bool post,
    const TH02_INPUT *const input)
{
    Fake_Called("Boss_UpdateTalk");
    return Fake_GetReturn("Boss_UpdateTalk", 1) != 0;
}

const BOSS_STRATEGY *Boss_GetStrategy(const uint8_t stage)
{
    Fake_Called("Boss_GetStrategy");
    return &m_Strategy;
}

void Boss_InitAllStrategies(void)
{
    Fake_Called("Boss_InitAllStrategies");
}
