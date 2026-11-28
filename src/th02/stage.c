#include "th02/bosses/boss.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/effects.h"
#include "th02/enemies.h"
#include "th02/pillars.h"
#include "th02/stage_private.h"

#include "core/base/assert.h"

#include <string.h>

static STAGE_STATE m_Stage;
const STAGE_STATE *const g_Stage = &m_Stage;
STAGE_STATE *const p_Stage = &m_Stage;

void Stage_Init(void)
{
    memset(&m_Stage, 0, sizeof(m_Stage));
    Background_Init();
    Pillars_Init();
    Effects_InitWeather();
}

void Stage_Begin(const uint8_t stage, const bool reduce_effects)
{
    m_Stage.index = stage;
    m_Stage.reduce_effects = reduce_effects;
    Pillars_ResetStage(stage);
    Effects_ResetWeatherStage(stage);
}

void Stage_Reset(void)
{
    memset(&m_Stage.world, 0, sizeof(m_Stage.world));
    memset(&m_Stage.scroll, 0, sizeof(m_Stage.scroll));
}

void Stage_SetKeys(const uint16_t keys)
{
    m_Stage.world.keys = keys;
}

void Stage_SetSlowdown(const uint8_t frames)
{
    m_Stage.world.slowdown = frames;
}

void Stage_SetMidbossRow(const int16_t row)
{
    m_Stage.world.midboss_row = row;
}

void Stage_RestartFrames(void)
{
    m_Stage.world.frame = 0;
}

void Stage_CountExtraBossFrame(void)
{
    m_Stage.world.extra_boss_frames++;
}

void Stage_Quit(void)
{
    m_Stage.world.quit = 1;
}

void Stage_ClearQuit(void)
{
    m_Stage.world.quit = 0;
}

void Stage_SetVSyncCount(const uint16_t count)
{
    m_Stage.world.vsync_count = count;
}

void Stage_ClearRowChange(void)
{
    m_Stage.scroll.row_changed = 0;
}

void Stage_SetMidbossActive(const bool active)
{
    m_Stage.world.midboss_active = active;
}

void Stage_AdvanceFrame(void)
{
    m_Stage.world.frame++;
}

void Stage_SetProgression(const uint8_t progression)
{
    m_Stage.world.progression = progression;
}

void Stage_ResetScrollPosition(void)
{
    m_Stage.scroll.line = 0;
    m_Stage.scroll.address = 0;
}

void Stage_ResetPages(void)
{
    m_Stage.scroll.front = 1;
    m_Stage.scroll.back = 0;
}

typedef enum {
    STAGE_FLOW_SCROLL,
    STAGE_FLOW_ENTER,
    STAGE_FLOW_FIGHT,
    STAGE_FLOW_LEAVE,
    STAGE_FLOW_DONE,
} STAGE_FLOW_PHASE;
typedef struct {
    STAGE_FLOW_PHASE phase;
    bool enemy_updates;
    bool after_tile_effect;
} STAGE_FLOW;
static STAGE_FLOW m_Flow;
static void M_Black(void)
{
    if (g_Stage->index == 2) {
        Palette_SetColor(0, 0, 0, 0);
        Palette_Show();
    }
}
void Stage_BeginFlow(const uint8_t stage, const bool reduce_effects)
{
    ASSERT(stage < 6);
    memset(&m_Flow, 0, sizeof(m_Flow));
    m_Flow.enemy_updates = true;
    m_Flow.after_tile_effect = stage < 3 || (stage == 3 && !reduce_effects);
    static const int16_t midboss_rows[] = { 116, 80, 103, 944, -1, 200 };
    Stage_SetMidbossRow(midboss_rows[stage]);
    Stage_SetProgression(0);
    p_Stage->scroll.speed = stage == 3 ? 2 : 1;
    p_Stage->scroll.interval = stage == 3 || stage == 4 ? 1
        : stage == 5                                    ? 2
                                                        : 4;
}
STAGE_FLOW_RESULT Stage_EnterBoss(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, const TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    if (m_Flow.phase == STAGE_FLOW_SCROLL && g_Stage->scroll.done == 1) {
        Stage_SetProgression(1);
        if (g_Stage->index == 3) {
            m_Flow.after_tile_effect = false;
        }
        M_Black();
        m_Flow.phase = STAGE_FLOW_ENTER;
    }
    if (m_Flow.phase != STAGE_FLOW_ENTER) {
        return STAGE_FLOW_RUNNING;
    }
    if (!Boss_BeginFight(patterns, assets, music, session, input)) {
        return STAGE_FLOW_WAIT;
    }
    Enemies_RemoveAll();
    m_Flow.enemy_updates = false;
    p_Stage->scroll.cycle = 255;
    m_Flow.phase = STAGE_FLOW_FIGHT;
    return STAGE_FLOW_BOSS_STARTED;
}
void Stage_InvalidateBoss(const uint8_t stage, const bool reduce_effects)
{
    if (m_Flow.phase == STAGE_FLOW_FIGHT) {
        Boss_InvalidateFight(stage, reduce_effects);
    }
}
void Stage_InvalidateEnemies(void)
{
    if (m_Flow.enemy_updates) {
        Enemies_Invalidate(Background_ScrollPages());
    }
}
void Stage_UpdateEffects(void)
{
    if (m_Flow.after_tile_effect) {
        Effects_UpdateWeather(
            Background_ScrollPages(), g_Stage->index, g_Stage->reduce_effects,
            &p_Stage->world.slowdown);
    }
}
void Stage_UpdateEnemies(
    const STAGE_DATA *const data, const PATTERN_BANK *const patterns,
    const uint8_t rank)
{
    if (m_Flow.enemy_updates) {
        Enemies_Update(
            Background_ScrollPages(), g_Stage->scroll.moved, data, patterns,
            g_Stage->world.frame, rank, 1);
    }
}
STAGE_FLOW_RESULT Stage_UpdateBoss(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    if (m_Flow.phase != STAGE_FLOW_FIGHT) {
        Stage_SetProgression(0);
        return STAGE_FLOW_RUNNING;
    }
    const BOSS_RESULT result =
        Boss_Update(patterns, assets, music, session, input);
    if (result == BOSS_WAIT) {
        return STAGE_FLOW_WAIT;
    }
    Stage_SetProgression((uint8_t)result);
    return STAGE_FLOW_RUNNING;
}
STAGE_FLOW_RESULT Stage_EndBoss(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, const TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    if (m_Flow.phase == STAGE_FLOW_FIGHT && g_Stage->world.progression == 2) {
        M_Black();
        m_Flow.phase = STAGE_FLOW_LEAVE;
    }
    if (m_Flow.phase == STAGE_FLOW_LEAVE) {
        if (!Boss_EndFight(patterns, assets, music, session, input)) {
            return STAGE_FLOW_WAIT;
        }
        m_Flow.phase = STAGE_FLOW_DONE;
    }
    return m_Flow.phase == STAGE_FLOW_DONE ? STAGE_FLOW_CLEARED
                                           : STAGE_FLOW_RUNNING;
}

// MAIN.EXE's gaiji/title tables (DGROUP), baked in verbatim.
typedef struct {
    const STAGE_TITLE_ASSETS *assets;
    uint8_t stage;
    uint8_t music_id;
    uint8_t music_timer;
    bool demo;
    bool banner_active;
} STAGE_TITLES;
static STAGE_TITLES m_Titles;
void Stage_BeginTitle(
    const STAGE_TITLE_ASSETS *const assets, const uint8_t stage,
    const bool demo)
{
    ASSERT(stage < 6);
    memset(&m_Titles, 0, sizeof(m_Titles));
    m_Titles.assets = assets;
    m_Titles.stage = stage;
    m_Titles.demo = demo;
    m_Titles.banner_active = true;
    m_Titles.music_id = stage * 2;
    m_Titles.music_timer = demo ? 0 : 1;
}
void Stage_RevealTitle(void)
{
    const STAGE_TITLE_ASSETS *const assets = m_Titles.assets;
    if (m_Titles.demo) {
        Text_PutGaijiString(18, 12, assets->demo_label, 0xc3);
    } else {
        if (m_Titles.stage == 5) {
            Text_PutGaijiString(16, 12, assets->extra_label, 0xc1);
        } else {
            uint8_t label[sizeof(assets->stage_label)];
            memcpy(label, assets->stage_label, sizeof(label));
            label[5] += m_Titles.stage;
            Text_PutGaijiString(22, 12, label, 0xc1);
        }
        Text_PutText(
            28 - assets->halfwidths[m_Titles.stage], 13,
            &assets->stages[m_Titles.stage], UINT16_MAX, 0xe1);
    }
}
void Stage_UpdateTitle(const uint32_t frame)
{
    if (!m_Titles.banner_active || frame != 160) {
        return;
    }
    if (!m_Titles.demo) {
        Text_PutText(4, 12, &m_Titles.assets->blank, UINT16_MAX, 0xe1);
        Text_PutText(4, 13, &m_Titles.assets->blank, UINT16_MAX, 0xe1);
    }
    m_Titles.banner_active = false;
}
void Stage_UpdateMusicTitle(void)
{
    if (m_Titles.music_timer == 0) {
        return;
    }
    if (m_Titles.music_timer == 1) {
        Text_PutGaiji(24, 23, 0xd8, 0xc1);
        Text_PutText(
            26, 23, &m_Titles.assets->music[m_Titles.music_id], UINT16_MAX,
            0xe1);
    }
    m_Titles.music_timer++;
    if (m_Titles.music_timer >= 160) {
        Text_PutText(24, 23, &m_Titles.assets->music_blank, UINT16_MAX, 0xe1);
        m_Titles.music_timer = 0;
    }
}
void Stage_BeginBossTitle(void)
{
    m_Titles.music_id = m_Titles.stage * 2 + 1;
    m_Titles.music_timer = 1;
}
