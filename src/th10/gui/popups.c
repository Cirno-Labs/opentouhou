#include "th10/gui/popups.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/game_time.h"
#include "th10/player.h"
#include "th10/playfield.h"
#include "th10/render.h"

#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 0xf
#define M_DRAW_PRIORITY 0x23
#define M_WRAP 0x2d0
#define M_FRAMES 60
#define M_DASH_GLYPH 10
// Numbers the sprites of ascii.anm that show digit 0 as a popup starts,
// after 52 frames and after 56 frames.
#define M_GLYPH_SPRITE 0xc4
#define M_FADING_GLYPH_SPRITE 0xcf
#define M_FADED_GLYPH_SPRITE 0xd9
#define M_FADING_FRAME 52
#define M_FADED_FRAME 56
#define M_SPREAD_FRAMES 8
#define M_ADVANCE 8.0f

static GUI_POPUPS m_Popups;
static ANM_VM m_Glyph;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

const GUI_POPUPS *const g_GuiPopups = &m_Popups;

static CHAIN_STATUS M_Update(void *const arg)
{
    const float speed = GameTime_GetSpeed();
    for (int32_t i = 0; i < GUI_POPUP_COUNT; i++) {
        GUI_POPUP *const popup = &m_Popups.popups[i];
        if (!popup->active) {
            continue;
        }
        popup->pos.y -= 0.5f * speed;
        FrameTimer_Tick(&popup->timer, speed);
        if (popup->timer.current > M_FRAMES) {
            popup->active = false;
        }
    }
    return CHAIN_CONTINUE;
}

// Returns the alpha of a popup at pos: fainter as the player comes near.
static uint32_t M_GetAlpha(const VEC3 pos)
{
    const float dx = g_Player->pos.x - pos.x;
    const float dy = g_Player->pos.y - pos.y;
    const int32_t distance = (int32_t)(dy * dy + dx * dx);
    if (distance > 0x1000) {
        return 0xd0;
    }
    if (distance > 0x400) {
        return (uint32_t)((distance - 0x400) * 0x80 / 0xc00 + 0x50);
    }
    return 0x50;
}

static int32_t M_GetSprite(const GUI_POPUP *const popup, const uint8_t glyph)
{
    if (popup->timer.current < M_FADING_FRAME || glyph == M_DASH_GLYPH) {
        return M_GLYPH_SPRITE + glyph;
    }
    if (popup->timer.current < M_FADED_FRAME) {
        return M_FADING_GLYPH_SPRITE + glyph;
    }
    return M_FADED_GLYPH_SPRITE + glyph;
}

// Draws popup's digits from the highest, spread apart over its first
// frames.
static void M_DrawPopup(const GUI_POPUP *const popup)
{
    float advance = M_ADVANCE;
    if (popup->timer.current < M_SPREAD_FRAMES) {
        advance = M_ADVANCE / popup->timer.elapsed;
    }
    const float width = (float)popup->length * advance * 0.5f;
    const VEC3 pos = { popup->pos.x - width, popup->pos.y, m_Glyph.pos.z };
    m_Glyph.pos = Playfield_ToScreen(pos);
    const uint32_t alpha = M_GetAlpha(popup->pos) << 24;
    m_Glyph.color = (popup->color & 0xffffffu) | alpha;
    for (int32_t i = popup->length - 1; i >= 0; i--) {
        Anm_SetSprite(&m_Glyph, M_GetSprite(popup, popup->glyphs[i]));
        Anm_DrawSprite(&m_Glyph, Render_GetDraw());
        m_Glyph.pos.x += advance;
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    for (int32_t i = 0; i < GUI_POPUP_COUNT; i++) {
        if (m_Popups.popups[i].active) {
            M_DrawPopup(&m_Popups.popups[i]);
        }
    }
    return CHAIN_CONTINUE;
}

RESULT Gui_RegisterPopups(void)
{
    memset(&m_Popups, 0, sizeof(m_Popups));
    memset(&m_Glyph, 0, sizeof(m_Glyph));
    Anm_InitVm(&m_Glyph);
    m_Glyph.file = ASCII_SLOT;
    Anm_SetSprite(&m_Glyph, M_GLYPH_SPRITE);
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void Gui_RemovePopups(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}

void Gui_ShowPopup(int32_t value, const VEC3 pos, const uint32_t color)
{
    if (m_Popups.next >= M_WRAP) {
        m_Popups.next = 0;
    }
    GUI_POPUP *const popup = &m_Popups.popups[m_Popups.next];
    popup->active = true;
    int32_t length = 0;
    if (value >= 0) {
        while (value != 0) {
            popup->glyphs[length++] = (uint8_t)(value % 10);
            value /= 10;
        }
    } else {
        popup->glyphs[0] = M_DASH_GLYPH;
        length = 1;
    }
    if (length == 0) {
        popup->glyphs[0] = 0;
        length = 1;
    }
    popup->length = length;
    popup->color = color;
    FrameTimer_Reset(&popup->timer);
    popup->pos = pos;
    m_Popups.next++;
}
