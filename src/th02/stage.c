#include "th02/stage.h"

#include "th02/background.h"
#include "th02/display/text.h"
#include "th02/effect_pool.h"
#include "th02/enemy_pool.h"
#include "th02/pillar_pool.h"
#include "th02/playfield.h"
#include "th02/session.h"
#include "th02/strings.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    const STAGE_TITLE_ASSETS *assets;
    uint8_t stage;
    uint8_t music_id;
    uint8_t music_timer;
    bool demo;
    bool banner_active;
} STAGE_TITLES;

static STAGE_STATE m_Stage;
const STAGE_STATE *const g_Stage = &m_Stage;

static STAGE_TITLES m_Titles;

// The music title's text RAM row and how long it stays, in frames.
#define MUSIC_ROW 23
#define MUSIC_FRAMES 160
// The note gaiji in front of the title, and the cells it takes.
#define MUSIC_NOTE 0xd8
#define MUSIC_NOTE_CELLS 2
// The original's field: the note at column 24 and a title padded to 24
// cells, so its centre is column 37.
#define MUSIC_FIELD_CENTRE 37

static const int16_t m_MidbossRows[] = { 116, 80, 103, 944, -1, 200 };

void Stage_Init(void)
{
    memset(&m_Stage, 0, sizeof(m_Stage));
    Background_Init();
    Playfield_Clear();
    PillarPool_Init();
    EffectPool_InitWeather();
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
    m_Stage.world.midboss_row = m_MidbossRows[stage];
    Background_SetScrollRate(
        stage == STAGE_4 ? 2 : 1,
        stage == STAGE_4 || stage == STAGE_5 //
            ? 1
            : stage == STAGE_EXTRA //
                ? 2
                : 4);
    m_Stage.index = stage;
    m_Stage.reduce_effects = reduce_effects;
    PillarPool_BeginStage(stage);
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

bool Stage_EnterBoss(void)
{
    if (m_Stage.phase != STAGE_PHASE_SCROLL
        || g_Background->page_scroll.done != 1) {
        return false;
    }
    m_Stage.world.progression = 1;
    M_Black();
    m_Stage.phase = STAGE_PHASE_ENTER;
    return true;
}

void Stage_FightBoss(void)
{
    ASSERT(m_Stage.phase == STAGE_PHASE_ENTER);
    EnemyPool_RemoveAll();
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

void Stage_RevealTitle(void)
{
    const STAGE_TITLE_ASSETS *const assets = m_Titles.assets;
    if (m_Titles.demo) {
        Text_PutLabel(18, 12, g_Strings[STRING_STAGE_LABEL_DEMO], 0xc3);
    } else {
        if (m_Titles.stage == STAGE_EXTRA) {
            const char *const extra = g_Strings[STRING_STAGE_LABEL_EXTRA];
            Text_PutLabel(16, 12, extra, 0xc1);
        } else {
            const char *const label = g_Strings[STRING_STAGE_LABEL];
            const uint16_t column = Text_PutLabel(22, 12, label, 0xc1);
            const uint8_t number =
                (uint8_t)(GAIJI_DIGIT_0 + 1 + m_Titles.stage);
            Text_PutGaiji(column, 12, number, 0xc1);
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
    const uint8_t width = m_Titles.assets->music_widths[m_Titles.music_id];
    const uint16_t cells = MUSIC_NOTE_CELLS + width;
    const uint16_t column = (uint16_t)(MUSIC_FIELD_CENTRE - cells / 2);
    if (m_Titles.music_timer == 1) {
        Text_PutGaiji(column, MUSIC_ROW, MUSIC_NOTE, 0xc1);
        Text_PutText(
            column + MUSIC_NOTE_CELLS, MUSIC_ROW,
            &m_Titles.assets->music[m_Titles.music_id], UINT16_MAX, 0xe1);
    }
    m_Titles.music_timer++;
    if (m_Titles.music_timer >= MUSIC_FRAMES) {
        Text_PutText(column, MUSIC_ROW, &m_Titles.assets->blank, cells, 0xe1);
        m_Titles.music_timer = 0;
    }
}

void Stage_BeginBossTitle(void)
{
    m_Titles.music_id = m_Titles.stage * 2 + 1;
    m_Titles.music_timer = 1;
}
