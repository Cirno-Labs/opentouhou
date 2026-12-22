#include "th06/item_pool.h"

#include "th06/anm.h"
#include "th06/ascii.h"
#include "th06/gui.h"
#include "th06/player.h"
#include "th06/playfield.h"
#include "th06/session.h"
#include "th06/sound.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <stdint.h>

#define M_FIRST_SCRIPT 0x215
#define M_FULL_POWER 128
#define M_COLLECT_LINE 128
#define M_THROW_FRAMES 60
#define M_FALL_SPEED -2.2f
#define M_MAX_FALL_SPEED 3.0f
#define M_GRAVITY 0.03f
#define M_HOMING_SPEED 8.0f
#define M_MAX_BOMBS 8
#define M_MAX_LIVES 8

// Holds the score of a point item on one difficulty.
typedef struct {
    int32_t high; // collected above the line
    int32_t base; // collected at the line, less step a pixel below it
    int32_t step;
} M_POINT_VALUE;

// Holds the score of a power item collected at full power, by
// power_item_combo.
static const int32_t m_PowerItemBonus[] = {
    10,   20,   30,   40,   50,   60,    70,    80,    90,    100,  200,
    300,  400,  500,  600,  700,  800,   900,   1000,  2000,  3000, 4000,
    5000, 6000, 7000, 8000, 9000, 10000, 11000, 12000, 51200,
};

static const int32_t m_PowerLevels[] = {
    8, 16, 32, 48, 64, 80, 96, 128, 999,
};

static const M_POINT_VALUE m_PointValues[] = {
    { 100000, 60000, 100 }, // easy
    { 100000, 60000, 100 }, // normal
    { 150000, 100000, 180 }, // hard
    { 200000, 150000, 270 }, // lunatic
    { 300000, 200000, 400 }, // extra
};

static ITEM m_Items[ITEM_COUNT];
static int32_t m_Next;
// Holds the slot of the item that asked for a bullet clear while
// m_ClearAsked is set. The item stays active until the update goes on
// after the clear, so that the clear's items cannot take its slot.
static bool m_ClearAsked;
static int32_t m_ClearSlot;
static bool m_Collected; // over the whole update, across a clear

// Adds count to power_item_combo, up to the last bonus, and returns its
// bonus. The comparison is unsigned, so a negative combo also takes the
// last bonus.
static int32_t M_AddCombo(const int32_t count)
{
    Session_SetPowerItemCombo(
        (int8_t)(g_Session->player.power_item_combo + count));
    if ((uint32_t)g_Session->player.power_item_combo
        >= ARRAY_SIZE(m_PowerItemBonus)) {
        Session_SetPowerItemCombo((int8_t)(ARRAY_SIZE(m_PowerItemBonus) - 1));
    }
    return m_PowerItemBonus[g_Session->player.power_item_combo];
}

// Returns whether the power became full, which clears the bullets.
static bool M_AddPower(const VEC3 pos, const int32_t amount)
{
    int32_t level = 0;
    while (g_Session->player.power >= m_PowerLevels[level]) {
        level++;
    }
    const int32_t previous_level = level;
    Session_SetPower((uint16_t)(g_Session->player.power + amount));
    const bool full = g_Session->player.power >= M_FULL_POWER;
    if (full) {
        Session_SetPower(M_FULL_POWER);
        Gui_ShowFullPowerPopup();
    }
    Session_AddScore(10);
    while (g_Session->player.power >= m_PowerLevels[level]) {
        level++;
    }
    Ascii_AddPopup(
        pos, level != previous_level ? -1 : 10,
        level != previous_level //
            ? COLOR_ARGB(0xff, 0x80, 0xc0, 0xff)
            : COLOR_WHITE);
    if (level != previous_level) {
        Sound_PlayEffect(SOUND_EFFECT_POWER_UP);
    }
    return full;
}

static bool M_CollectPower(const VEC3 pos)
{
    bool full = false;
    if (g_Session->player.power >= M_FULL_POWER) {
        const int32_t amount = M_AddCombo(1);
        Session_AddScore(amount);
        Ascii_AddPopup(
            pos, amount,
            amount >= 12800 ? COLOR_ARGB(0xff, 0xff, 0xff, 0x00) : COLOR_WHITE);
    } else {
        Session_SetPowerItemCombo(0);
        full = M_AddPower(pos, 1);
    }
    Session_AddRank(1);
    return full;
}

// Leaves power_item_combo as it is below full power, and changes no rank,
// unlike a small power item.
static bool M_CollectBigPower(const VEC3 pos)
{
    if (g_Session->player.power >= M_FULL_POWER) {
        const int32_t amount = M_AddCombo(8);
        Session_AddScore(amount);
        Ascii_AddPopup(
            pos, amount,
            amount >= 12800 ? COLOR_ARGB(0xff, 0xff, 0xff, 0x00) : COLOR_WHITE);
        return false;
    }
    return M_AddPower(pos, 8);
}

// Scores by the whole pixel of the height, but adds rank by the exact
// height.
static void M_CollectPoint(const VEC3 pos)
{
    const int32_t difficulty = g_Session->run.difficulty;
    if (difficulty >= 0 && difficulty < (int32_t)ARRAY_SIZE(m_PointValues)) {
        const M_POINT_VALUE *const value = &m_PointValues[difficulty];
        const int32_t y = X87_Ftol(pos.y);
        const int32_t amount = y < M_COLLECT_LINE
            ? value->high
            : value->base - (y - M_COLLECT_LINE) * value->step;
        Ascii_AddPopup(
            pos, amount,
            amount >= value->high //
                ? COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
                : COLOR_WHITE);
        Session_AddScore(amount);
    }
    Session_AddPointItem();
    Session_AddRank(pos.y < M_COLLECT_LINE ? 30 : 3);
}

// Returns whether item filled the power, which clears the bullets.
static bool M_Collect(const ITEM *const item)
{
    bool full = false;
    switch (item->type) {
    case ITEM_POWER:
        full = M_CollectPower(item->pos);
        break;
    case ITEM_POINT:
        M_CollectPoint(item->pos);
        break;
    case ITEM_BIG_POWER:
        full = M_CollectBigPower(item->pos);
        break;
    case ITEM_BOMB:
        if (g_Session->player.bombs < M_MAX_BOMBS) {
            Session_AddBombs(1);
        }
        Session_AddRank(5);
        break;
    case ITEM_LIFE:
        if (g_Session->player.lives < M_MAX_LIVES) {
            Session_AddLives(1);
        }
        Session_AddRank(200);
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        break;
    case ITEM_FULL_POWER:
        if (g_Session->player.power < M_FULL_POWER) {
            full = true;
            Gui_ShowFullPowerPopup();
            Sound_PlayEffect(SOUND_EFFECT_POWER_UP);
            Ascii_AddPopup(item->pos, -1, COLOR_ARGB(0xff, 0x80, 0xc0, 0xff));
        }
        Session_SetPower(M_FULL_POWER);
        Gui_RedrawHudValue(GUI_HUD_POWER);
        Session_AddScore(1000);
        Ascii_AddPopup(item->pos, 1000, COLOR_WHITE);
        break;
    case ITEM_STAR: {
        const int32_t amount =
            Player_IsBombing() ? 100 : g_Session->player.graze / 3 * 10 + 500;
        Session_AddScore(amount);
        Ascii_AddPopup2(item->pos, amount, COLOR_WHITE);
    } break;
    default:
        break;
    }
    return full;
}

static void M_Home(ITEM *const item)
{
    const float angle = Player_GetAngleFrom(item->pos);
    X87_SinCosScale(
        angle, M_HOMING_SPEED, &item->velocity.x, &item->velocity.y);
    item->state = ITEM_HOMING;
}

// Moves item and returns false when it fell out of the bottom of the play
// area, which frees it.
static bool M_Move(ITEM *const item)
{
    item->pos = Vec3_Add(item->pos, item->velocity);
    if (g_Playfield->area.height + 16.0f <= item->pos.y) {
        item->active = false;
        Session_SubRank(3);
        return false;
    }
    if (item->velocity.y < M_MAX_FALL_SPEED) {
        item->velocity.y += M_GRAVITY;
    } else {
        item->velocity.y = M_MAX_FALL_SPEED;
    }
    return true;
}

// Moves item for this frame. Returns false when it fell out.
static bool M_Update(ITEM *const item)
{
    // A thrown item stays thrown after it lands, so it falls and never
    // homes at full power. Only ItemPool_CollectAll makes it home.
    if (item->state == ITEM_THROWN) {
        if (item->timer.current < M_THROW_FRAMES) {
            const float t = (float)item->timer.current / (float)M_THROW_FRAMES;
            const VEC3 from = Vec3_Scale(item->velocity, 1.0f - t);
            const VEC3 to = Vec3_Scale(item->target, t);
            item->pos = Vec3_Add(to, from);
            return true;
        }
        if (item->timer.current == M_THROW_FRAMES) {
            item->velocity = (VEC3) {};
        }
        return M_Move(item);
    }
    if (item->state == ITEM_HOMING
        || (g_Session->player.power >= M_FULL_POWER
            && g_Player->pos.y < M_COLLECT_LINE)) {
        M_Home(item);
    } else {
        item->velocity.x = 0.0f;
        item->velocity.z = 0.0f;
        if (item->velocity.y < M_FALL_SPEED) {
            item->velocity.y = M_FALL_SPEED;
        }
    }
    return M_Move(item);
}

const ITEM *ItemPool_GetSlots(void)
{
    return m_Items;
}

void ItemPool_Reset(void)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        m_Items[i] = (ITEM) {};
    }
    m_Next = 0;
    m_ClearAsked = false;
    m_Collected = false;
}

ITEM_RESULT ItemPool_Update(void)
{
    const VEC3 size = { 16.0f, 16.0f, 16.0f };
    int32_t first = 0;
    if (m_ClearAsked) {
        m_Items[m_ClearSlot].active = false;
        first = m_ClearSlot + 1;
        m_ClearAsked = false;
    } else {
        m_Collected = false;
    }
    for (int32_t i = first; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items[i];
        if (!item->active || !M_Update(item)) {
            continue;
        }
        if (Player_TouchesGrazeBox(item->pos, size)) {
            m_Collected = true;
            if (M_Collect(item)) {
                m_ClearAsked = true;
                m_ClearSlot = i;
                return (ITEM_RESULT) { .clear_bullets = true };
            }
            item->active = false;
            continue;
        }
        Timer_Tick(&item->timer);
        Anm_Step(&item->vm);
    }
    if (m_Collected) {
        Sound_PlayEffect(SOUND_EFFECT_ITEM);
    }
    return (ITEM_RESULT) {};
}

void ItemPool_Spawn(
    const VEC3 pos, const ITEM_TYPE type, const ITEM_STATE state)
{
    ITEM *item = &m_Items[m_Next];
    for (int32_t tries = 0; tries < ITEM_COUNT; tries++) {
        m_Next++;
        if (item->active) {
            if (m_Next >= ITEM_COUNT) {
                m_Next = 0;
                item = m_Items;
            } else {
                item++;
            }
            continue;
        }
        if (m_Next >= ITEM_COUNT) {
            m_Next = 0;
        }
        item->active = true;
        item->pos = pos;
        item->velocity = (VEC3) { 0.0f, M_FALL_SPEED, 0.0f };
        item->type = (int8_t)type;
        item->state = (int8_t)state;
        Timer_Set(&item->timer, 0);
        if (state == ITEM_THROWN) {
            item->target.x = Random_F32() * 288.0f + 48.0f;
            item->target.y = Random_F32() * 192.0f - 64.0f;
            item->target.z = 0.0f;
            item->velocity = item->pos;
        }
        Anm_StartScript(&item->vm, (int32_t)type + M_FIRST_SCRIPT);
        item->vm.color = COLOR_WHITE;
        item->on_screen = true;
        return;
    }
}

void ItemPool_SpawnDrops(const ITEM_DROP *const drops, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        ItemPool_Spawn(drops[i].pos, drops[i].type, ITEM_HOMING);
    }
}

void ItemPool_CollectAll(void)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        if (m_Items[i].active) {
            m_Items[i].state = ITEM_HOMING;
        }
    }
}

void ItemPool_DropDeathItems(const VEC3 pos, const bool last_life)
{
    if (!last_life) {
        ItemPool_Spawn(pos, ITEM_BIG_POWER, ITEM_THROWN);
        for (int32_t i = 0; i < 5; i++) {
            ItemPool_Spawn(pos, ITEM_POWER, ITEM_THROWN);
        }
    } else {
        for (int32_t i = 0; i < 5; i++) {
            ItemPool_Spawn(pos, ITEM_FULL_POWER, ITEM_THROWN);
        }
    }
}

void ItemPool_Draw(void)
{
    ANM_DRAW draw = Playfield_GetScreenDraw();
    draw.interpolate = true;
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items[i];
        if (!item->active) {
            continue;
        }
        item->vm.pos = (VEC3) {
            g_Playfield->area.x + item->pos.x,
            g_Playfield->area.y + item->pos.y,
            0.01f,
        };
        if (item->pos.y < -8.0f) {
            item->vm.pos.y = 8.0f + g_Playfield->area.y;
            if (item->on_screen) {
                Anm_SetSprite(&item->vm, item->type + 0x207);
                item->on_screen = false;
            }
            int32_t alpha =
                255 - X87_Ftol((8.0f - item->pos.y) * 255.0f / 128.0f);
            if (alpha < 64) {
                alpha = 64;
            }
            item->vm.color =
                (item->vm.color & 0xffffffu) | (uint32_t)alpha << 24;
        } else if (!item->on_screen) {
            Anm_SetSprite(&item->vm, item->type + 0x200);
            item->on_screen = true;
            item->vm.color = COLOR_WHITE;
        }
        Anm_DrawUnrotated(&item->vm, &draw);
    }
}
