#include "th11/popup_pool.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/render.h"

#include "core/base/assert.h"

#include <string.h>

#define M_CALC_PRIORITY 15
#define M_DRAW_PRIORITY 41
#define M_WRAP 10
#define M_FRAMES 60
#define M_DASH_GLYPH 10
#define M_GLYPH_SPRITE 0xc4
#define M_FADING_GLYPH_SPRITE 0xcf
#define M_FADED_GLYPH_SPRITE 0xd9
#define M_FADING_FRAME 52
#define M_FADED_FRAME 56
#define M_SPREAD_FRAMES 8
#define M_ADVANCE 8.0f

static POPUP_POOL m_Pool;
static ANM_VM m_Glyph;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static const VEC3 *m_PlayerPos;
static uint32_t m_PresentationGenerations[POPUP_COUNT];

const POPUP_POOL *const g_PopupPool = &m_Pool;

static void M_Delete(void *const arg)
{
    Chain_Remove(&m_DrawElem);
    Anm_InitVm(&m_Glyph);
    m_PlayerPos = nullptr;
    memset(&m_Pool, 0, sizeof(m_Pool));
    memset(m_PresentationGenerations, 0, sizeof(m_PresentationGenerations));
}

static CHAIN_STATUS M_Update(void *const arg)
{
    const float speed = GameTime_GetSpeed();
    for (int32_t i = 0; i < POPUP_COUNT; i++) {
        POPUP *const popup = &m_Pool.popups[i];
        if (!popup->active) {
            continue;
        }
        popup->pos.y = (float)(popup->pos.y - (double)speed * 0.5);
        FrameTimer_Tick(&popup->timer, speed);
        if (popup->timer.current > M_FRAMES) {
            popup->active = false;
        }
    }
    return CHAIN_CONTINUE;
}

static uint32_t M_GetAlpha(const VEC3 pos)
{
    const float dx = m_PlayerPos->x - pos.x;
    const float dy = m_PlayerPos->y - pos.y;
    const int32_t distance = (int32_t)(dx * dx + dy * dy);
    if (distance > 16384) {
        return 208;
    }
    if (distance > 4096) {
        return (uint32_t)((distance - 4096) * 160 / 12288 + 48);
    }
    return 48;
}

static int32_t M_GetSprite(const POPUP *const popup, const uint8_t glyph)
{
    if (popup->timer.current < M_FADING_FRAME || glyph == M_DASH_GLYPH) {
        return M_GLYPH_SPRITE + glyph;
    }
    if (popup->timer.current < M_FADED_FRAME) {
        return M_FADING_GLYPH_SPRITE + glyph;
    }
    return M_FADED_GLYPH_SPRITE + glyph;
}

static void M_DrawPopup(const int32_t index)
{
    const POPUP *const popup = &m_Pool.popups[index];
    float advance = M_ADVANCE;
    if (popup->timer.current < M_SPREAD_FRAMES) {
        advance = (float)(8.0 / popup->timer.elapsed);
    }
    m_Glyph.pos.x =
        (float)(popup->pos.x - (float)popup->length * advance * 0.5 + 224.0);
    m_Glyph.pos.y = (float)(popup->pos.y + 16.0);
    m_Glyph.color = (popup->color & 0xffffffu) | (M_GetAlpha(popup->pos) << 24);
    ANM_DRAW draw = *Render_GetDraw();
    for (int32_t i = popup->length - 1; i >= 0; i--) {
        const ANM_FILE *const file = Anm_GetFile(ASCII_SLOT);
        const ANM_SPRITE *const sprite =
            &file->sprites[M_GetSprite(popup, popup->glyphs[i])];
        m_Glyph.sprite_data = sprite;
        m_Glyph.uv[0] = (VEC2) { sprite->u0, sprite->v0 };
        m_Glyph.uv[1] = (VEC2) { sprite->u1, sprite->v0 };
        m_Glyph.uv[2] = (VEC2) { sprite->u0, sprite->v1 };
        m_Glyph.uv[3] = (VEC2) { sprite->u1, sprite->v1 };
        // Each glyph changes width and UVs, retaining the first sprite's
        // height.
        m_Glyph.sprite_width = sprite->width;
        m_Glyph.scale_changed = true;
        m_Glyph.presentation_generation = m_PresentationGenerations[index];
        draw.part = (uint32_t)(popup->length - 1 - i);
        Anm_DrawSprite(&m_Glyph, &draw);
        m_Glyph.pos.x += advance;
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    Render_SetFog(false);
    for (int32_t i = 0; i < POPUP_COUNT; i++) {
        if (m_Pool.popups[i].active) {
            M_DrawPopup(i);
        }
    }
    return CHAIN_CONTINUE;
}

RESULT PopupPool_Register(const VEC3 *const player_pos)
{
    PopupPool_Remove();
    FAIL_IF(player_pos == nullptr, "Popup player position is missing");
    const ANM_FILE *const file = Anm_GetFile(ASCII_SLOT);
    FAIL_IF(
        file == nullptr || file->sprite_count <= 9 + M_FADED_GLYPH_SPRITE,
        "Popup glyphs are missing from ascii.anm");
    memset(&m_Pool, 0, sizeof(m_Pool));
    memset(m_PresentationGenerations, 0, sizeof(m_PresentationGenerations));
    Anm_InitVm(&m_Glyph);
    m_Glyph.file = ASCII_SLOT;
    Anm_SetSprite(&m_Glyph, M_GLYPH_SPRITE);
    m_PlayerPos = player_pos;
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Delete;
    RESULT result = Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
    if (!IS_OK(result)) {
        PopupPool_Remove();
        return result;
    }
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    result = Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
    if (!IS_OK(result)) {
        PopupPool_Remove();
    }
    return result;
}

void PopupPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void PopupPool_Show(int32_t value, const VEC3 pos, const uint32_t color)
{
    ASSERT(m_PlayerPos != nullptr);
    if (m_Pool.next >= M_WRAP) {
        m_Pool.next = 0;
    }
    POPUP *const popup = &m_Pool.popups[m_Pool.next];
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
    FrameTimer_Set(&popup->timer, -1);
    popup->pos = pos;
    Anm_RenewPresentation(&m_Glyph);
    m_PresentationGenerations[m_Pool.next] = m_Glyph.presentation_generation;
    m_Pool.next++;
}
