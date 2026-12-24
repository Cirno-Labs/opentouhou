#include "th01/item_pool.h"

#include "th01/assets/loaders/font_assets.h"
#include "th01/audio.h"
#include "th01/display/draw.h"
#include "th01/display/shape.h"
#include "th01/hud.h"
#include "th01/player.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/strings.h"

#include "core/base/utils.h"
#include "pc98/zun/math16.h"

#include <string.h>

#define ITEMS_BOMB_COUNT 4
#define ITEMS_POINT_COUNT 10
#define ITEM_BOMB_IMAGE 32
#define ITEM_POINT_IMAGE 33

typedef enum {
    ITEM_FREE = 0,
    ITEM_SPLASH = 1,
    ITEM_FALL = 2,
    ITEM_BOUNCE = 3,
    ITEM_COLLECTED = 99,
    ITEM_COLLECTED_OVER_CAP = 100,
} ITEM_FLAG;

typedef struct {
    int16_t left;
    int16_t top;
    int16_t reserved;
    int16_t velocity_y;
    uint8_t flag;
    uint8_t radius_or_time;
} ITEM;

typedef struct {
    ITEM bombs[ITEMS_BOMB_COUNT];
    ITEM points[ITEMS_POINT_COUNT];
} ITEM_POOL;

static ITEM_POOL m_Items;

static const char m_CodePoints[] = " BombExtend!!0123456789１萬";
static const DRAW_TEXT_STYLE m_Style = { .weight = DRAW_TEXT_NORMAL };

static bool M_Visible(const ITEM *const item)
{
    return item->flag > ITEM_SPLASH && item->flag < ITEM_COLLECTED;
}

static int16_t M_SecondLeft(const ITEM *const item)
{
    const int32_t left = item->left - 16;
    return (int16_t)CLAMP(left, 0, 576);
}

static void M_Text(
    const FONTS_TEXT *const font, const char *const text, const int16_t left,
    const int16_t top)
{
    Draw_Text(font, text, left, top, 7, &m_Style);
}

static void M_Collect(ITEM *const item, const bool bomb)
{
    const int32_t delta = item->left - g_Player->left;
    if (!M_Visible(item) || delta <= -24 || delta >= 24 || item->top <= 344) {
        return;
    }
    Sprite_Restore16(item->left, item->top, 32, 32);
    item->velocity_y = -2;
    item->radius_or_time = 16;
    if (item->top >= 368) {
        item->top = 368;
    }
    if (bomb && g_Player->remaining_bombs < 5) {
        Player_GainBomb();
        Hud_BombsPut(g_Player->remaining_bombs, g_Player->remaining_bombs - 1);
        item->flag = ITEM_COLLECTED;
    } else {
        if (bomb) {
            Score_AddPoints(10000);
        } else {
            Session_RaisePointValue();
            Score_AddPoints(g_Session->point_value);
        }
        Score_Put();
        item->flag = ITEM_COLLECTED_OVER_CAP;
    }
    Audio_PlayEffect(AUDIO_EFFECT_ITEM);
}

static void M_Popup(
    ITEM *const item, const PTN *const sprites, const FONTS_TEXT *const font,
    const bool bomb)
{
    const int16_t left = bomb //
        ? item->left
        : item->left > 600 //
            ? 600
            : item->left;
    // The point wrapper expands its nominal 40-pixel width to 48 pixels.
    Sprite_Restore16(left, item->top, bomb ? 32 : 48, 16);
    if (bomb && item->flag == ITEM_COLLECTED) {
        Sprite_Restore16(
            M_SecondLeft(item), Math16_Wrap(item->top + 16), 64, 16);
    }
    item->top = Math16_Wrap(item->top + item->velocity_y);
    item->radius_or_time--;
    if (item->radius_or_time == 0) {
        item->flag = ITEM_FREE;
        return;
    }
    if (bomb) {
        const STRING text =
            item->flag == ITEM_COLLECTED ? STRING_ITEM_BOMB : STRING_ITEM_POINT;
        M_Text(font, g_Strings[text], left, item->top);
        if (item->flag == ITEM_COLLECTED) {
            M_Text(
                font, g_Strings[STRING_ITEM_EXTEND], M_SecondLeft(item),
                Math16_Wrap(item->top + 16));
        }
    } else {
        char text[6] = "     ";
        uint16_t value = g_Session->point_value;
        int32_t i = 4;
        while (value != 0) {
            text[i--] = (char)('0' + value % 10);
            value /= 10;
        }
        M_Text(font, text, left, item->top);
    }
}

static void M_Update(
    ITEM *const item, const PTN *const sprites, const FONTS_TEXT *const font,
    const bool bomb)
{
    if (item->flag == ITEM_FREE) {
        return;
    }
    M_Collect(item, bomb);
    const int32_t image = bomb ? ITEM_BOMB_IMAGE : ITEM_POINT_IMAGE;
    if (item->flag == ITEM_SPLASH) {
        const int16_t x = Math16_Wrap(item->left + 16);
        const int16_t y = Math16_Wrap(item->top + 16);
        Shape_EllipseArcErase(
            x, y, item->radius_or_time, item->radius_or_time, 8, 0, 255);
        item->radius_or_time += 4;
        if (item->radius_or_time >= 48) {
            item->flag = ITEM_FALL;
            return;
        }
        Shape_EllipseArcPut(
            x, y, item->radius_or_time, item->radius_or_time, 7, 8, 0, 255);
    } else if (item->flag == ITEM_FALL || item->flag == ITEM_BOUNCE) {
        Sprite_PtnErase(sprites, image, -1, item->left, item->top);
        if (item->flag == ITEM_FALL) {
            item->top = Math16_Wrap(item->top + item->velocity_y);
            if (item->top >= 368) {
                item->velocity_y = -8;
                item->flag = ITEM_BOUNCE;
            }
        }
        if (item->flag == ITEM_BOUNCE) {
            item->top = Math16_Wrap(item->top + item->velocity_y);
            item->velocity_y = Math16_Wrap(item->velocity_y + 1);
            if (item->top >= 400) {
                item->flag = ITEM_FREE;
                if (!bomb) {
                    Session_ClearPointValue();
                }
                return;
            }
        }
        Sprite_PtnPut(sprites, image, -1, item->left, item->top);
    } else if (item->flag >= ITEM_COLLECTED) {
        M_Popup(item, sprites, font, bomb);
    }
}

void ItemPool_Init(void)
{
    memset(&m_Items, 0, sizeof(m_Items));
}

RESULT ItemPool_LoadFont(
    const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    FONTS_TEXT *const out)
{
    return FontAssets_LoadGameText(font, m_CodePoints, allocator, out);
}

RESULT ItemPool_ValidateAssets(
    const PTN *const sprites, const FONTS_TEXT *const font)
{
    FAIL_IF(
        sprites == nullptr || sprites->pixels == nullptr || sprites->count < 34,
        "Missing item sprites");
    FAIL_IF(font == nullptr, "Missing item popup font");
    for (const char *c = m_CodePoints; *c != '\0' && (uint8_t)*c < 128; c++) {
        const TEXT_GLYPH *const glyph =
            FontAssets_FindGlyph(font, (uint32_t)*c);
        FAIL_IF(
            glyph == nullptr || glyph->width != 8, "Missing item popup glyph");
    }
    const TEXT_GLYPH *const one = FontAssets_FindGlyph(font, 0xff11);
    const TEXT_GLYPH *const ten_thousand = FontAssets_FindGlyph(font, 0x842c);
    FAIL_IF(
        one == nullptr || one->width != 16 || ten_thousand == nullptr
            || ten_thousand->width != 16,
        "Missing item cap glyph");
    return OK;
}

void ItemPool_Add(const int16_t left, const int16_t top, const bool bomb)
{
    ITEM *const slots = bomb ? m_Items.bombs : m_Items.points;
    const int32_t count = bomb ? ITEMS_BOMB_COUNT : ITEMS_POINT_COUNT;
    for (int32_t i = 0; i < count; i++) {
        if (slots[i].flag == ITEM_FREE) {
            slots[i] = (ITEM) {
                .left = left,
                .top = top,
                .velocity_y = 2,
                .flag = ITEM_SPLASH,
                .radius_or_time = 4,
            };
            return;
        }
    }
}

void ItemPool_Reset(void)
{
    for (int32_t i = 0; i < ITEMS_BOMB_COUNT; i++) {
        m_Items.bombs[i].flag = ITEM_FREE;
    }
    for (int32_t i = 0; i < ITEMS_POINT_COUNT; i++) {
        m_Items.points[i].flag = ITEM_FREE;
    }
}

void ItemPool_Render(const PTN *const sprites)
{
    for (int32_t i = 0; i < ITEMS_BOMB_COUNT + ITEMS_POINT_COUNT; i++) {
        const bool bomb = i < ITEMS_BOMB_COUNT;
        const ITEM *const item =
            bomb ? &m_Items.bombs[i] : &m_Items.points[i - ITEMS_BOMB_COUNT];
        if (M_Visible(item)) {
            Sprite_PtnPut(
                sprites, bomb ? ITEM_BOMB_IMAGE : ITEM_POINT_IMAGE, -1,
                item->left, item->top);
        }
    }
}

void ItemPool_UpdateAndRender(
    const PTN *const sprites, const FONTS_TEXT *const font)
{
    for (int32_t i = 0; i < ITEMS_BOMB_COUNT; i++) {
        M_Update(&m_Items.bombs[i], sprites, font, true);
    }
    for (int32_t i = 0; i < ITEMS_POINT_COUNT; i++) {
        M_Update(&m_Items.points[i], sprites, font, false);
    }
}
