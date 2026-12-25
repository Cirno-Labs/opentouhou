#include "th10/gui/draw.h"

#include "th10/ascii.h"
#include "th10/gui/state.h"
#include "th10/player.h"
#include "th10/playfield.h"
#include "th10/render.h"
#include "th10/session.h"

#include "core/base/color.h"
#include "core/gfx.h"
#include "stg/chain.h"

#include <string.h>

#define M_DRAW_PRIORITY 0x2b
#define M_HIGH_SCRIPT 10
#define M_SCORE_SCRIPT 20
#define M_LIVES_SCRIPT 30
#define M_POWER_SCRIPT 47
#define M_FAITH_SCRIPT 51
#define M_TIMER_SCRIPT 80
#define M_MARKER_SCRIPT 0 // of ascii.anm
// Numbers the sprites of digit 0 in front.anm: of the score, continues and
// power, and of faith.
#define M_DIGIT_SPRITE 8
#define M_FAITH_DIGIT_SPRITE 0x1e
#define M_NINTH_DIGIT_INTERRUPT 4
#define M_FAITH_SHOWN_INTERRUPT 2
#define M_FAITH_DIMMED_INTERRUPT 3
#define M_POWER_PER_UNIT 20 // a whole power, 1.00 on screen
// Sets the width of the faith gauge per calc left on it.
#define M_FAITH_GAUGE_SCALE 0.2923077f
#define M_FAITH_GAUGE_HEIGHT 2.0f
#define M_BOSS_GAUGE_WIDTH 342.0f
#define M_MARKER_Y 480.0f

static GUI_DRAW m_Draw;
static CHAIN_ELEM m_DrawElem;

const GUI_DRAW *const g_GuiDraw = &m_Draw;

static void M_SetDigit(ANM_VM *const vm, const int32_t digit)
{
    Anm_SetSprite(vm, M_DIGIT_SPRITE + digit);
}

static void M_ShowLives(void)
{
    for (int32_t i = 0; i < GUI_LIFE_ICONS; i++) {
        m_Draw.lives[i].shown = i < g_Session->player.lives;
    }
}

static void M_ShowPower(void)
{
    const int32_t power = g_Session->player.power;
    const int32_t whole = power / M_POWER_PER_UNIT;
    const int32_t hundredths =
        power % M_POWER_PER_UNIT * 100 / M_POWER_PER_UNIT;
    M_SetDigit(&m_Draw.power[0], whole);
    M_SetDigit(&m_Draw.power[2], hundredths / 10);
    M_SetDigit(&m_Draw.power[3], hundredths % 10);
}

// Dims the faith row while the player stands under it, and shows it again
// once the player leaves a wider box.
static void M_DimFaith(void)
{
    const VEC3 pos = g_Player->pos;
    int16_t interrupt = 0;
    if (!m_Draw.faith.dimmed && pos.y > 416.0f && pos.x < -128.0f) {
        interrupt = M_FAITH_DIMMED_INTERRUPT;
        m_Draw.faith.dimmed = true;
    } else if (m_Draw.faith.dimmed && (pos.y < 400.0f || pos.x > -112.0f)) {
        interrupt = M_FAITH_SHOWN_INTERRUPT;
        m_Draw.faith.dimmed = false;
    }
    if (interrupt == 0) {
        return;
    }
    m_Draw.faith.label.pending_interrupt = interrupt;
    for (int32_t i = 0; i < GUI_FAITH_DIGITS; i++) {
        m_Draw.faith.digits[i].pending_interrupt = interrupt;
    }
    m_Draw.faith.trailer.pending_interrupt = interrupt;
}

static void M_StepFaith(void)
{
    M_DimFaith();
    Anm_Step(&m_Draw.faith.label);
    int32_t value = g_Session->faith.value;
    int32_t divisor = 10000;
    for (int32_t i = 0; i < GUI_FAITH_DIGITS; i++) {
        const int32_t digit = value / divisor;
        value %= divisor;
        divisor /= 10;
        Anm_SetSprite(&m_Draw.faith.digits[i], M_FAITH_DIGIT_SPRITE + digit);
        Anm_Step(&m_Draw.faith.digits[i]);
    }
    Anm_Step(&m_Draw.faith.trailer);
}

// Shows value in row's digits, from the ones up; the digits past the
// highest show 0.
static void M_ShowRow(GUI_SCORE_ROW *const row, int32_t value)
{
    for (int32_t i = 0; i < GUI_SCORE_DIGITS; i++) {
        M_SetDigit(&row->digits[i], value % 10);
        value /= 10;
    }
}

static void M_StepScore(const int32_t score)
{
    M_ShowRow(&m_Draw.high, g_Session->score.high);
    M_ShowRow(&m_Draw.score, score);
    for (int32_t i = 0; i < GUI_SCORE_DIGITS; i++) {
        Anm_Step(&m_Draw.high.digits[i]);
        Anm_Step(&m_Draw.score.digits[i]);
    }
    M_SetDigit(&m_Draw.high.continues, g_Session->score.high_continues);
    M_SetDigit(&m_Draw.score.continues, g_Session->player.continues);
    Anm_Step(&m_Draw.high.continues);
    Anm_Step(&m_Draw.score.continues);
}

static void M_Draw(ANM_VM *const vm)
{
    Anm_DrawSprite(vm, Render_GetDraw());
}

void Gui_DrawFaithGauge(
    const VEC2 at, const uint32_t shadow_color, const uint32_t bar_color)
{
    const int32_t calcs = g_Session->faith.gauge.current;
    if (calcs == 0) {
        return;
    }
    const float right = (float)calcs * M_FAITH_GAUGE_SCALE + at.x;
    const VEC2 shadow = { right, at.y + M_FAITH_GAUGE_HEIGHT };
    Anm_DrawBox(at, shadow, shadow_color);
    const VEC2 bar_at = { at.x - 1.0f, at.y - 1.0f };
    const VEC2 bar = { right - 1.0f, shadow.y - 1.0f };
    Anm_DrawBox(bar_at, bar, bar_color);
}

// Draws the faith gauge under the play area, in the alpha of the faith
// row.
static void M_DrawFaithGauge(void)
{
    const uint32_t alpha = m_Draw.faith.label.color & 0xff000000u;
    const VEC2 at = { 51.0f, 461.0f };
    Gui_DrawFaithGauge(at, alpha, alpha | 0xffffffu);
}

// Draws the boss's life gauge as a white bar over its black shadow, and
// each mark over it up to the gauge, in the mark's color.
static void M_DrawBossGauge(void)
{
    const float gauge = g_Gui->boss.gauge;
    if (gauge <= 0.0f) {
        return;
    }
    const float right = gauge * M_BOSS_GAUGE_WIDTH + 41.0f;
    const VEC2 shadow = { right, 25.0f };
    Anm_DrawBox((VEC2) { 41.0f, 23.0f }, shadow, COLOR_ARGB(0xff, 0, 0, 0));
    const VEC2 bar = { right - 1.0f, 24.0f };
    Anm_DrawBox((VEC2) { 40.0f, 22.0f }, bar, COLOR_WHITE);
    for (int32_t i = 0; i < GUI_BOSS_SECTION_COUNT; i++) {
        const GUI_BOSS_SECTION *const section = &g_Gui->boss.sections[i];
        if (section->ratio == 0.0f) {
            continue;
        }
        const float ratio = section->ratio < gauge ? section->ratio : gauge;
        const VEC2 mark = { ratio * M_BOSS_GAUGE_WIDTH + 40.0f, 24.0f };
        Anm_DrawBox((VEC2) { 40.0f, 22.0f }, mark, (uint32_t)section->color);
    }
}

// Draws the marker under boss 0 while it is marked, and its timer while
// one runs.
static void M_DrawBoss(void)
{
    if (!g_Gui->boss.present) {
        return;
    }
    if (g_Gui->boss.marker.shown) {
        M_Draw(&m_Draw.marker);
    }
    if (g_Gui->boss.seconds >= 0 && !Gui_IsMsgRunning()) {
        for (int32_t i = 0; i < GUI_TIMER_DIGITS; i++) {
            M_Draw(&m_Draw.timer[i]);
        }
    }
}

static CHAIN_STATUS M_DrawGui(void *const arg)
{
    M_Draw(&m_Draw.high.continues);
    M_Draw(&m_Draw.score.continues);
    for (int32_t i = 0; i < GUI_SCORE_DIGITS; i++) {
        M_Draw(&m_Draw.high.digits[i]);
        M_Draw(&m_Draw.score.digits[i]);
    }
    for (int32_t i = 0; i < GUI_LIFE_ICONS; i++) {
        M_Draw(&m_Draw.lives[i]);
    }
    for (int32_t i = 0; i < GUI_POWER_SPRITES; i++) {
        M_Draw(&m_Draw.power[i]);
    }
    M_Draw(&m_Draw.faith.label);
    for (int32_t i = 0; i < GUI_FAITH_DIGITS; i++) {
        M_Draw(&m_Draw.faith.digits[i]);
    }
    M_Draw(&m_Draw.faith.trailer);
    M_DrawFaithGauge();
    M_DrawBossGauge();
    M_DrawBoss();
    return CHAIN_CONTINUE;
}

static void M_StartRow(GUI_SCORE_ROW *const row, const int32_t script)
{
    Anm_StartScript(&row->continues, GUI_SLOT, script);
    for (int32_t i = 0; i < GUI_SCORE_DIGITS; i++) {
        Anm_StartScript(&row->digits[i], GUI_SLOT, script + 1 + i);
    }
}

RESULT Gui_RegisterDraw(void)
{
    Chain_InitElem(&m_DrawElem, M_DrawGui, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void Gui_RemoveDraw(void)
{
    Chain_Remove(&m_DrawElem);
}

void Gui_StartPanel(void)
{
    memset(&m_Draw, 0, sizeof(m_Draw));
    M_StartRow(&m_Draw.high, M_HIGH_SCRIPT);
    M_StartRow(&m_Draw.score, M_SCORE_SCRIPT);
    for (int32_t i = 0; i < GUI_LIFE_ICONS; i++) {
        Anm_StartScript(&m_Draw.lives[i], GUI_SLOT, M_LIVES_SCRIPT + i);
    }
    for (int32_t i = 0; i < GUI_POWER_SPRITES; i++) {
        Anm_StartScript(&m_Draw.power[i], GUI_SLOT, M_POWER_SCRIPT + i);
    }
    Anm_StartScript(&m_Draw.faith.label, GUI_SLOT, M_FAITH_SCRIPT);
    for (int32_t i = 0; i < GUI_FAITH_DIGITS; i++) {
        const int32_t script = M_FAITH_SCRIPT + 1 + i;
        Anm_StartScript(&m_Draw.faith.digits[i], GUI_SLOT, script);
    }
    const int32_t trailer = M_FAITH_SCRIPT + 1 + GUI_FAITH_DIGITS;
    Anm_StartScript(&m_Draw.faith.trailer, GUI_SLOT, trailer);
    for (int32_t i = 0; i < GUI_TIMER_DIGITS; i++) {
        Anm_StartScript(&m_Draw.timer[i], GUI_SLOT, M_TIMER_SCRIPT + i);
    }
    Anm_StartScript(&m_Draw.marker, ASCII_SLOT, M_MARKER_SCRIPT);
    M_ShowLives();
    M_ShowPower();
}

void Gui_StepPanel(const int32_t score)
{
    M_ShowLives();
    M_ShowPower();
    for (int32_t i = 0; i < GUI_LIFE_ICONS; i++) {
        Anm_Step(&m_Draw.lives[i]);
    }
    for (int32_t i = 0; i < GUI_POWER_SPRITES; i++) {
        Anm_Step(&m_Draw.power[i]);
    }
    for (int32_t i = 0; i < GUI_TIMER_DIGITS; i++) {
        Anm_Step(&m_Draw.timer[i]);
    }
    M_StepFaith();
    M_StepScore(score);
}

void Gui_StepScore(const int32_t score)
{
    M_StepScore(score);
}

void Gui_ShowNinthDigit(const bool high)
{
    GUI_SCORE_ROW *const row = high ? &m_Draw.high : &m_Draw.score;
    row->digits[GUI_SCORE_DIGITS - 1].pending_interrupt =
        M_NINTH_DIGIT_INTERRUPT;
}

void Gui_ShowTimer(const int32_t seconds, const int16_t interrupt)
{
    if (interrupt != 0) {
        for (int32_t i = 0; i < GUI_TIMER_DIGITS; i++) {
            m_Draw.timer[i].pending_interrupt = interrupt;
        }
    }
    M_SetDigit(&m_Draw.timer[0], seconds / 10);
    M_SetDigit(&m_Draw.timer[1], seconds % 10);
}

void Gui_StepMarker(const int16_t interrupt, const float x, const uint8_t alpha)
{
    if (interrupt != 0) {
        m_Draw.marker.pending_interrupt = interrupt;
    }
    Anm_Step(&m_Draw.marker);
    m_Draw.marker.pos.x = Playfield_ToScreen((VEC3) { x, 0.0f, 0.0f }).x;
    m_Draw.marker.pos.y = M_MARKER_Y;
    m_Draw.marker.color =
        (m_Draw.marker.color & 0x00ffffffu) | ((uint32_t)alpha << 24);
}
