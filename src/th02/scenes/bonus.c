#include "th02/scenes/bonus.h"

#include "th02/assets/state.h"
#include "th02/audio.h"
#include "th02/bomb.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/effects.h"
#include "th02/game_manager.h"
#include "th02/hud.h"
#include "th02/items.h"
#include "th02/performance.h"
#include "th02/player.h"
#include "th02/program.h"
#include "th02/score.h"
#include "th02/stage.h"
#include "th02/wait.h"

#include "core/base/assert.h"

#include <string.h>

static const char m_Title[] = "BONUS";

typedef struct {
    int8_t rank;
    int16_t performance;
    int16_t point_items;
    uint8_t bombs_used;
    uint8_t misses;
    uint8_t start_bombs;
    uint8_t start_lives;
    uint32_t sigma_frames;
} BONUS_RUN;

typedef struct {
    WAIT wait;
    uint8_t waits;
    bool leaving;
    HUD_WIPE leave;
} BONUS;

static BONUS m_Bonus;

static void M_DrawTitle(void)
{
    Hud_WipePlayfield();
    Palette_SetTone(62);
    Text_PutGaijiString(24, 4, Text_ToGaiji(m_Title).glyphs, 0xe1);
}

static void M_DrawRow(
    const BONUS_ASSETS *const assets, const BONUS_LABEL label,
    const int16_t value)
{
    ASSERT(label >= BONUS_RANK && label <= BONUS_EXTRA_TIME);
    const uint16_t row =
        label < BONUS_EXTRA_CLEAR ? label : label - BONUS_EXTRA_CLEAR;
    const uint16_t y = 6 + row * 2;
    Text_PutText(8, y, &assets->labels[label], UINT16_MAX, 0xe1);
    Text_PutNumber(22, y, 5, value, TRAM_WHITE, true);
}

// Draws the total with six digits in normal play or seven in Extra.
static void M_DrawMultiply(
    const BONUS_ASSETS *const assets, const int16_t points,
    const int32_t sum_x10, const int32_t total_x10, const uint8_t digits)
{
    ASSERT(digits == 6 || digits == 7);
    Text_PutText(6, 18, &assets->point, UINT16_MAX, 0xe1);
    Text_PutNumber(10, 18, 3, points, TRAM_WHITE, true);
    Text_PutText(18, 18, &assets->times, UINT16_MAX, 0xe1);
    Text_PutNumber(22, 18, 5, sum_x10, TRAM_WHITE, true);
    Text_PutText(34, 18, &assets->equals, UINT16_MAX, 0xe1);
    Text_PutNumber(50 - digits * 2, 18, digits, total_x10, TRAM_WHITE, true);
}

static int16_t M_Word(const int32_t value)
{
    return (int16_t)(uint16_t)value;
}

static int16_t M_Positive(const int32_t value)
{
    const int16_t word = M_Word(value);
    return word < 0 ? 0 : word;
}

static void M_Row(
    const BONUS_ASSETS *const assets, const BONUS_LABEL label,
    int16_t *const sum, const int16_t value)
{
    M_DrawRow(assets, label, value);
    *sum = M_Word((int32_t)*sum + value / 10);
}

static void M_Wait(const INPUT_SAMPLE *const input)
{
    Wait_Key(&m_Bonus.wait, input);
}

static RESULT M_Init(void)
{
    memset(&m_Bonus, 0, sizeof(m_Bonus));
    return OK;
}

// Awards the stage bonus with retail's signed wrap.
static void M_Grant(
    const BONUS_ASSETS *const assets, const BONUS_RUN *const run,
    const bool extra)
{
    int16_t sum = 0;
    M_DrawTitle();
    if (extra) {
        M_Row(assets, BONUS_EXTRA_CLEAR, &sum, 10000);
        M_Row(
            assets, BONUS_EXTRA_MISSES, &sum,
            M_Positive(20000 - run->misses * 4000));
        M_Row(
            assets, BONUS_EXTRA_BOMBS, &sum,
            M_Positive(20000 - run->bombs_used * 4000));
        const int16_t time =
            M_Positive((int32_t)(uint16_t)(20000u - run->sigma_frames));
        M_Row(assets, BONUS_EXTRA_TIME, &sum, time / 10 * 10);
    } else {
        M_Row(assets, BONUS_RANK, &sum, M_Word(run->rank * 2000));
        M_Row(
            assets, BONUS_PERFORMANCE, &sum,
            M_Word(((int32_t)run->performance + 16) * 200));
        M_Row(
            assets, BONUS_BOMBS, &sum,
            M_Positive(2500 - run->bombs_used * 500));
        M_Row(
            assets, BONUS_MISSES, &sum, M_Positive(3000 - run->misses * 1000));
        M_Row(
            assets, BONUS_START_BOMBS, &sum,
            M_Word((4 - run->start_bombs) * 800));
        M_Row(
            assets, BONUS_START_LIVES, &sum,
            M_Word((4 - run->start_lives) * 1000));
        if (sum > 25600) {
            sum = 25600;
        }
    }
    const int32_t sum_x10 = (int32_t)sum * 10;
    const int32_t total_x10 =
        (int32_t)((uint32_t)sum_x10 * (uint32_t)(int32_t)run->point_items);
    M_DrawMultiply(assets, run->point_items, sum_x10, total_x10, extra ? 7 : 6);
    const int32_t amount = total_x10 / 10;
    Score_AddPoints((uint32_t)amount);
    Audio_ResetEffects();
    Score_GrantBonus();
    Audio_UpdateEffects();
}

static RESULT M_Begin(SCENE)
{
    const SESSION *const session = &g_Program.run.session;
    const BONUS_RUN run = {
        .rank = session->rank,
        .performance = g_Performance->value,
        .point_items = g_Items->point_count,
        .bombs_used = g_Bomb->stage_bombs,
        .misses = g_PlayerMiss->stage_misses,
        .start_bombs = session->start_bombs,
        .start_lives = session->start_lives,
        .sigma_frames = g_Stage->world.extra_boss_frames,
    };
    const bool extra = session->stage == STAGE_EXTRA;
    memset(&m_Bonus, 0, sizeof(m_Bonus));
    m_Bonus.waits = session->stage < STAGE_3 || extra ? 2 : 1;
    M_Grant(&g_Assets->gameplay.bonus, &run, extra);
    M_Wait(g_Input);
    // Up is the mask the release/press wait senses.
    Stage_SetKeys(GAME_KEY_UP);
    return OK;
}

// Records the Extra clear and pops with the ending as the next stage.
static void M_EndExtra(SESSION *const session)
{
    const int8_t place = Saves_RecordClear(
        &g_Program.run.scores, session->shot_type, true,
        session->continues_used);
    g_Program.run.save_scores = place >= 0;
    Score_ClearDelta();
    session->stage = STAGE_ENDING;
    Scene_Pop();
}

// Begins the next stage once the leave wipe ends, then pops.
static void M_Leave(void)
{
    if (!Hud_UpdateWipe(&m_Bonus.leave)) {
        return;
    }
    const PROGRAM_ASSETS *const assets = g_Assets;
    SESSION *const session = &g_Program.run.session;
    Score_ClearDelta();
    const uint8_t completed_stage = session->stage;
    session->stage++;
    if (completed_stage < STAGE_3) {
        Effects_SetSparkDrift(0);
    }
    if (completed_stage == STAGE_1) {
        Effects_StopLightning();
    }
    Audio_FadeSong(40);
    Draw_ClipReset();
    GameManager_BeginStage(
        &assets->stages[session->stage],
        &assets->stage_patterns[session->stage],
        &assets->bombs[session->shot_type]);
    Scene_Pop();
}

static void M_Update(void)
{
    if (m_Bonus.leaving) {
        M_Leave();
        return;
    }
    if (!Wait_Ready(&m_Bonus.wait, g_Input, 0)) {
        return;
    }
    if (--m_Bonus.waits != 0) {
        M_Wait(g_Input);
        return;
    }
    SESSION *const session = &g_Program.run.session;
    if (session->stage == STAGE_EXTRA) {
        M_EndExtra(session);
        return;
    }
    Hud_BeginWipe(&m_Bonus.leave, true);
    m_Bonus.leaving = true;
}

const SCENE_STRATEGY g_SceneBonus = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
};
