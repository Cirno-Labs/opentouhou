#include "th01/gameplay/state.h"

#include "th01/display/video.h"
#include "th01/pellets.h"
#include "th01/stage.h"

#include <string.h>

GAMEPLAY g_Gameplay;
const GAMEPLAY_ASSETS *g_GameplayAssets;

const PTN *Gameplay_StageSprites(void)
{
    const GAMEPLAY_ASSETS *const a = g_GameplayAssets;
    return g_Gameplay.boss_stage ? &a->boss_stage : &a->stage;
}

void Gameplay_SyncSession(void)
{
    Session_Store(g_Stage->score, g_Player->remaining_bombs, g_Pellets->speed);
}

const BOSS_STRATEGY *Gameplay_Boss(void)
{
    const BOSS boss = g_Stage->boss;
    return boss == BOSS_NONE ? nullptr : BossStrategy_Get(boss);
}

const void *Gameplay_BossAssets(void)
{
    return g_GameplayAssets->bosses[g_Stage->boss];
}

BOSS_CONTEXT Gameplay_BossContext(
    const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    const GAMEPLAY_ASSETS *const a = g_GameplayAssets;
    return (BOSS_CONTEXT) {
        .miko = &a->miko,
        .stage = Gameplay_StageSprites(),
        .raw = raw,
        .host_tick = host_tick,
    };
}

bool Gameplay_BossCall(
    bool (*const call)(const void *assets, const BOSS_CONTEXT *ctx),
    const INPUT_SAMPLE *const raw, const uint64_t host_tick)
{
    const BOSS_CONTEXT ctx = Gameplay_BossContext(raw, host_tick);
    return call(Gameplay_BossAssets(), &ctx);
}

void Gameplay_CopyPage(const int32_t from, const int32_t to)
{
    memcpy(g_Video->pages[to], g_Video->pages[from], VIDEO_PAGE_SIZE);
}

void Gameplay_Sense(const INPUT_SAMPLE *const raw)
{
    if (Input_SenseGame(raw, false)) {
        Player_Hit();
    }
}

void Gameplay_Draw(
    const char *const text, const int32_t left, const int32_t top,
    const uint8_t color, const GAME_TEXT_WEIGHT weight, const bool clear)
{
    const GAME_TEXT_STYLE style = {
        .weight = weight,
        .clear_background = clear,
    };
    Text_Draw(&g_GameplayAssets->menu_font, text, left, top, color, &style);
}
