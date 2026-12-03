#include "th02/stage.h"

#include "th02/background.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/effects.h"
#include "th02/enemies.h"
#include "th02/pillars.h"
#include "th02/playfield.h"
#include "th02/session.h"

#include "core/base/assert.h"

#include <string.h>

typedef struct {
    bool enemy_updates;
    bool after_tile_effect;
} STAGE_FLOW;

typedef struct {
    const STAGE_TITLE_ASSETS *assets;
    uint8_t stage;
    uint8_t music_id;
    uint8_t music_timer;
    bool demo;
    bool banner_active;
} STAGE_TITLES;

static STAGE_STATE m_Stage;
static STAGE_FLOW m_Flow;
static STAGE_TITLES m_Titles;
const STAGE_STATE *const g_Stage = &m_Stage;

static const int16_t m_MidbossRows[] = { 116, 80, 103, 944, -1, 200 };

void Stage_Init(void)
{
    memset(&m_Stage, 0, sizeof(m_Stage));
    Background_Init();
    Playfield_Clear();
    Pillars_Init();
    Effects_InitWeather();
}

void Stage_Begin(
    const STAGE_TITLE_ASSETS *const titles, const uint8_t stage,
    const bool demo, const bool reduce_effects)
{
    ASSERT(stage < STAGE_COUNT);
    memset(&m_Stage.world, 0, sizeof(m_Stage.world));
    Background_ClearPages();
    Playfield_Clear();
    m_Stage.world.slowdown = 1;
    m_Stage.phase = STAGE_PHASE_SCROLL;
    memset(&m_Flow, 0, sizeof(m_Flow));
    m_Flow.enemy_updates = true;
    m_Flow.after_tile_effect =
        stage < STAGE_4 || (stage == STAGE_4 && !reduce_effects);
    m_Stage.world.midboss_row = m_MidbossRows[stage];
    Background_SetScrollRate(
        stage == STAGE_4 ? 2 : 1,
        stage == STAGE_4 || stage == STAGE_5 ? 1
            : stage == STAGE_EXTRA           ? 2
                                             : 4);
    m_Stage.index = stage;
    m_Stage.reduce_effects = reduce_effects;
    Pillars_BeginStage(stage);
    memset(&m_Titles, 0, sizeof(m_Titles));
    m_Titles.assets = titles;
    m_Titles.stage = stage;
    m_Titles.demo = demo;
    m_Titles.banner_active = true;
    m_Titles.music_id = stage * 2;
    m_Titles.music_timer = demo ? 0 : 1;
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

void Stage_SetMidbossActive(const bool active)
{
    m_Stage.world.midboss_active = active;
}

void Stage_AdvanceFrame(void)
{
    m_Stage.world.frame++;
}

static void M_Black(void)
{
    if (g_Stage->index == 2) {
        Palette_SetColor(0, 0, 0, 0);
        Palette_Show();
    }
}

void Stage_EnterBoss(void)
{
    if (m_Stage.phase == STAGE_PHASE_SCROLL
        && g_Background->page_scroll.done == 1) {
        m_Stage.world.progression = 1;
        if (m_Stage.index == 3) {
            m_Flow.after_tile_effect = false;
        }
        M_Black();
        m_Stage.phase = STAGE_PHASE_ENTER;
    }
}

void Stage_FightBoss(void)
{
    ASSERT(m_Stage.phase == STAGE_PHASE_ENTER);
    Enemies_RemoveAll();
    m_Flow.enemy_updates = false;
    Background_StopCycling();
    m_Stage.phase = STAGE_PHASE_FIGHT;
}

void Stage_SetProgression(const uint8_t progression)
{
    m_Stage.world.progression = progression;
}

void Stage_LeaveBoss(void)
{
    if (m_Stage.phase == STAGE_PHASE_FIGHT && m_Stage.world.progression == 2) {
        M_Black();
        m_Stage.phase = STAGE_PHASE_LEAVE;
    }
}

void Stage_ClearBoss(void)
{
    ASSERT(m_Stage.phase == STAGE_PHASE_LEAVE);
    m_Stage.phase = STAGE_PHASE_DONE;
}

void Stage_InvalidateEnemies(void)
{
    if (m_Flow.enemy_updates) {
        Enemies_Invalidate();
    }
}

void Stage_UpdateEffects(void)
{
    if (m_Flow.after_tile_effect) {
        Effects_UpdateWeather(
            g_Stage->index, g_Stage->reduce_effects, &m_Stage.world.slowdown);
    }
}

void Stage_UpdateEnemies(
    const STAGE_DATA *const data, const PATTERN_BANK *const patterns,
    const uint8_t rank)
{
    if (m_Flow.enemy_updates) {
        Enemies_Update(
            g_Background->page_scroll.moved, data, patterns,
            g_Stage->world.frame, rank, 1);
    }
}

void Stage_RevealTitle(void)
{
    const STAGE_TITLE_ASSETS *const assets = m_Titles.assets;
    if (m_Titles.demo) {
        Text_PutGaijiString(18, 12, assets->demo_label, 0xc3);
    } else {
        if (m_Titles.stage == STAGE_EXTRA) {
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
