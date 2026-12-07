#include "th07/item_pool.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/effect_pool.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/replay.h"
#include "th07/session.h"
#include "th07/sound.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <stdint.h>

#define M_FIRST_SCRIPT 0x2c4
#define M_FIRST_SPRITE 0x2ac
#define M_FIRST_MARKER 0x2b6
#define M_FULL_POWER 128
#define M_RANK_LINE 128.0f
#define M_THROW_FRAMES 60
#define M_FALL_SPEED -2.2f
#define M_MAX_FALL_SPEED 3.0f
#define M_GRAVITY 0.03f
#define M_RISE_SPEED -0.5f
#define M_DROP_SPEED -0.9f
#define M_MAX_BOMBS 8
#define M_MAX_LIVES 8
#define M_POINT_VALUE 50000
#define M_YELLOW COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_LEVEL_UP_COLOR COLOR_ARGB(0xff, 0xff, 0xc0, 0xa0)
#define M_CHERRY_COLOR COLOR_ARGB(0xff, 0xff, 0x40, 0x40)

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

static ITEM m_Items[ITEM_COUNT];
static int32_t m_Next;
// Holds the slot of the item that asked for a bullet clear while
// m_ClearAsked is set. The item stays active until the update goes on
// after the clear, so that the clear's items cannot take its slot.
static bool m_ClearAsked;
static int32_t m_ClearSlot;
// Hold the state of the whole update, across a clear.
static int32_t m_Amount;
static bool m_Collected;

static int32_t M_Power(void)
{
    return X87_Ftol(g_Session->player.power);
}

static int32_t M_Cherry(void)
{
    return g_Session->cherry.value - g_Session->cherry.offset;
}

static bool M_IsCherryFull(void)
{
    return g_Session->cherry.value >= g_Session->cherry.max;
}

static void M_ConvertPowerItems(const int32_t except)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items[i];
        if (!item->active || i == except) {
            continue;
        }
        if (item->type == ITEM_POWER || item->type == ITEM_BIG_POWER) {
            // A thrown item loses where it dropped, so it jumps.
            if (item->velocity.y > M_RISE_SPEED) {
                item->velocity = (VEC3) { 0.0f, M_RISE_SPEED, 0.0f };
            }
            EffectPool_Spawn(EFFECT_EXPLOSION, item->pos, 1, COLOR_WHITE);
            item->type = ITEM_CHERRY;
            Anm_StartScript(&item->vm, M_FIRST_SCRIPT + ITEM_CHERRY);
        }
    }
}

// Fills the power and turns the power items but the one in slot into
// cherry items. Returns whether the bullets clear: outside a spell card.
static bool M_FillPower(const int32_t slot)
{
    Session_SetPower((float)M_FULL_POWER);
    Session_DrawChecksumKeys();
    Gui_ShowFullPowerPopup();
    M_ConvertPowerItems(slot);
    return !g_Session->fight.spell_card;
}

// Returns whether the bullets clear as the power fills.
static bool M_AddPower(
    const ITEM *const item, const int32_t slot, const int32_t amount)
{
    int32_t level = 0;
    while (M_Power() >= m_PowerLevels[level]) {
        level++;
    }
    const int32_t previous_level = level;
    Session_AddPower(amount);
    bool clear = false;
    if (M_Power() >= M_FULL_POWER) {
        clear = M_FillPower(slot);
    }
    Session_AddScore(10);
    while (M_Power() >= m_PowerLevels[level]) {
        level++;
    }
    if (level != previous_level) {
        Ascii_AddPopup(item->pos, -1, M_LEVEL_UP_COLOR);
        Sound_PlayEffect(SOUND_EFFECT_POWER_UP);
    } else {
        Ascii_AddPopup(item->pos, 10, COLOR_WHITE);
    }
    return clear;
}

// Adds one to power_item_combo, up to the last bonus, and returns its
// bonus. The comparison is unsigned, so a negative combo also takes the
// last bonus.
static int32_t M_AddCombo(void)
{
    Session_SetPowerItemCombo((int8_t)(g_Session->player.power_item_combo + 1));
    if ((uint32_t)g_Session->player.power_item_combo
        >= ARRAY_SIZE(m_PowerItemBonus)) {
        Session_SetPowerItemCombo((int8_t)(ARRAY_SIZE(m_PowerItemBonus) - 1));
    }
    return m_PowerItemBonus[g_Session->player.power_item_combo];
}

static bool M_CollectPower(
    const ITEM *const item, const int32_t slot, int32_t *const amount)
{
    bool clear = false;
    if (M_Power() >= M_FULL_POWER) {
        *amount = M_AddCombo();
        Session_AddScore(*amount);
        Ascii_AddPopup(
            item->pos, *amount, *amount >= 12800 ? M_YELLOW : COLOR_WHITE);
    } else {
        Session_SetPowerItemCombo(0);
        clear = M_AddPower(item, slot, 1);
    }
    Session_AddRank(1);
    return clear;
}

// Shows amount at full power without scoring it: the original shows a
// value it never sets there.
static bool M_CollectBigPower(
    const ITEM *const item, const int32_t slot, const int32_t amount)
{
    if (M_Power() >= M_FULL_POWER) {
        Ascii_AddPopup(
            item->pos, amount, amount >= 1000 ? M_YELLOW : COLOR_WHITE);
        return false;
    }
    return M_AddPower(item, slot, 8);
}

// Returns the score of a point item at its height: full above the item
// line or when pulled in by the Border, else 100 less per whole pixel
// below the line.
static int32_t M_PointValue(const ITEM *const item)
{
    const float line = g_Player->shot_type.item_line;
    if (item->pos.y < line || item->full_value) {
        return M_POINT_VALUE;
    }
    return M_POINT_VALUE - X87_Ftol(item->pos.y - line) * 100;
}

static uint32_t M_PointColor(const ITEM *const item)
{
    return item->pos.y < g_Player->shot_type.item_line || item->full_value
        ? M_YELLOW
        : COLOR_WHITE;
}

static int32_t M_NextExtendItems(const int32_t extends)
{
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA) {
        if (extends < 3) {
            return extends * 75 + 50;
        }
        if (extends < 5) {
            return (extends - 3) * 150 + 300;
        }
        return (extends - 5) * 200 + 800;
    }
    if (extends == 0) {
        return 200;
    }
    if (extends == 1) {
        return 500;
    }
    return (extends - 2) * 500 + 800;
}

static void M_AddLifeOrBomb(void)
{
    if (X87_Ftol(g_Session->player.lives) < M_MAX_LIVES) {
        Session_AddLives(1);
    } else if (X87_Ftol(g_Session->player.bombs) < M_MAX_BOMBS) {
        Session_AddBombs(1);
    } else {
        return;
    }
    Sound_PlayEffect(SOUND_EFFECT_EXTEND);
    Session_AddRank(200);
}

static void M_CollectPoint(const ITEM *const item, int32_t *const amount)
{
    *amount = M_PointValue(item);
    if (*amount >= M_POINT_VALUE) {
        if (M_Cherry() > M_POINT_VALUE) {
            *amount = M_Cherry();
        }
    } else if (M_Cherry() > M_POINT_VALUE) {
        *amount += (M_Cherry() - M_POINT_VALUE) / 5;
    }
    *amount -= *amount % 10;
    Ascii_AddPopup(item->pos, *amount, M_PointColor(item));
    Session_AddScore(*amount);
    Session_AddPointItem();
    // Adds rank by a fixed line, unlike the score.
    Session_AddRank(item->pos.y < M_RANK_LINE ? 10 : 3);
    if (g_Session->player.extends < 0) {
        return;
    }
    // Wins every extend that the total reaches, not only the next.
    while (true) {
        Session_SetNextExtend(M_NextExtendItems(g_Session->player.extends));
        if (g_Session->player.point_items_total
            < g_Session->player.next_extend_items) {
            break;
        }
        M_AddLifeOrBomb();
        Session_AddExtend();
    }
}

// Returns whether the bullets clear: even during a spell card, unlike for
// a power item.
static bool M_CollectFullPower(const ITEM *const item, const int32_t slot)
{
    const bool clear = M_Power() < M_FULL_POWER;
    if (clear) {
        Gui_ShowFullPowerPopup();
        Sound_PlayEffect(SOUND_EFFECT_POWER_UP);
        Ascii_AddPopup(item->pos, -1, M_LEVEL_UP_COLOR);
        M_ConvertPowerItems(slot);
    }
    Session_SetPower((float)M_FULL_POWER);
    Session_DrawChecksumKeys();
    Session_AddScore(1000);
    Ascii_AddPopup(item->pos, 1000, COLOR_WHITE);
    return clear;
}

static int32_t M_GrazeValue(void)
{
    const int32_t amount = g_Session->player.graze_total / 40 * 10 + 300;
    return amount <= 0 ? 10 : amount;
}

// Scores by the start of the bomb but adds cherry by its run, and adds the
// cherry of odd slots in a bomb without the plus.
static void M_CollectStar(
    const ITEM *const item, const int32_t slot, int32_t *const amount)
{
    *amount = g_Player->state.bomb_started ? 100 : M_GrazeValue();
    Ascii_AddPopup2(item->pos, *amount, COLOR_WHITE);
    Session_AddScore(*amount);
    if (!Player_IsBombing()) {
        Player_AddCherry(20);
    } else if ((slot & 1) == 0) {
        Player_AddCherry(10);
    } else {
        Player_AddCherryNoPlus(10);
    }
}

static void M_CollectCherry(const ITEM *const item, int32_t *const amount)
{
    if (M_IsCherryFull()) {
        *amount = M_PointValue(item);
        *amount -= *amount % 10;
        Ascii_AddPopup(item->pos, *amount, M_PointColor(item));
        Session_AddScore(*amount);
    }
    *amount = 1000 + g_Session->stats.spell_cards_captured * 100;
    if (!M_IsCherryFull()) {
        Ascii_AddPopup(item->pos, *amount, M_CHERRY_COLOR);
    }
    Player_AddCherry(*amount);
}

static void M_CollectBossStar(const ITEM *const item, int32_t *const amount)
{
    *amount = M_GrazeValue();
    if (M_IsCherryFull()) {
        Ascii_AddPopup(item->pos, *amount, COLOR_WHITE);
    }
    Session_AddScore(*amount);
    *amount = 100;
    if (!M_IsCherryFull()) {
        Ascii_AddPopup(item->pos, *amount, M_CHERRY_COLOR);
    }
    Player_AddCherry(*amount);
}

// Collects the item in slot. amount holds the last amount that a collect
// of this update set, as the original keeps it across items.
// Returns whether item filled the power in a way that clears the bullets.
static bool M_Collect(
    const ITEM *const item, const int32_t slot, int32_t *const amount)
{
    bool clear = false;
    switch (item->type) {
    case ITEM_POWER:
        clear = M_CollectPower(item, slot, amount);
        break;
    case ITEM_POINT:
        M_CollectPoint(item, amount);
        break;
    case ITEM_BIG_POWER:
        clear = M_CollectBigPower(item, slot, *amount);
        break;
    case ITEM_BOMB:
        if (X87_Ftol(g_Session->player.bombs) < M_MAX_BOMBS) {
            Session_AddBombs(1);
        }
        Session_AddRank(5);
        break;
    case ITEM_FULL_POWER:
        clear = M_CollectFullPower(item, slot);
        break;
    case ITEM_LIFE:
        M_AddLifeOrBomb();
        break;
    case ITEM_STAR:
        M_CollectStar(item, slot, amount);
        break;
    case ITEM_CHERRY:
        M_CollectCherry(item, amount);
        break;
    case ITEM_BORDER_STAR:
        Player_AddCherry(30);
        Player_AddCherryNoPlus(70);
        break;
    case ITEM_BOSS_STAR:
        M_CollectBossStar(item, amount);
        break;
    default:
        break;
    }
    return clear;
}

static bool M_IsPulled(const ITEM *const item)
{
    const bool full_power = M_Power() >= M_FULL_POWER
        || g_Session->run.difficulty >= DIFFICULTY_EXTRA;
    const bool above_line =
        full_power && g_Player->pos.y < g_Player->shot_type.item_line;
    return item->state == ITEM_HOMING || above_line
        || g_Player->border_state == PLAYER_BORDER_RUNNING;
}

static void M_Pull(ITEM *const item)
{
    if (g_Player->state.value == PLAYER_RESPAWNING) {
        // Drops the item from a slow rise, at its sideways speed.
        item->velocity.y = M_RISE_SPEED;
        item->state = ITEM_FALLING;
        return;
    }
    const float angle = Player_GetAngleFrom(item->pos);
    X87_SinCosScale(
        angle, g_Player->shot_type.item_pull_speed, &item->velocity.x,
        &item->velocity.y);
    item->state = ITEM_HOMING;
    if (g_Player->border_state == PLAYER_BORDER_RUNNING) {
        item->full_value = true;
    }
}

// Moves item and returns false when it fell out of the bottom of the play
// area, which frees it.
static bool M_Move(ITEM *const item)
{
    item->pos =
        Vec3_Add(item->pos, Vec3_Scale(item->velocity, GameTime_GetSpeed()));
    if (g_Playfield->area.height + 16.0f <= item->pos.y) {
        item->active = false;
        Session_SubRank(3);
        return false;
    }
    if (item->velocity.y < M_MAX_FALL_SPEED) {
        item->velocity.y += M_GRAVITY * GameTime_GetSpeed();
    } else {
        item->velocity.y = M_MAX_FALL_SPEED;
    }
    return true;
}

// Moves item for this frame. Returns false when it fell out.
static bool M_Update(ITEM *const item)
{
    if (item->state == ITEM_THROWN) {
        if (item->timer.current < M_THROW_FRAMES) {
            const float t =
                Timer_GetFloat(&item->timer) / (float)M_THROW_FRAMES;
            const VEC3 from = Vec3_Scale(item->velocity, 1.0f - t);
            const VEC3 to = Vec3_Scale(item->target, t);
            item->pos = Vec3_Add(to, from);
            return true;
        }
        // Lands as a falling item, unlike th06's, which stays thrown.
        if (item->timer.current == M_THROW_FRAMES) {
            item->velocity = (VEC3) {};
            item->state = ITEM_FALLING;
        }
        return M_Move(item);
    }
    if (M_IsPulled(item)) {
        M_Pull(item);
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
    m_Amount = 0;
    m_Collected = false;
}

ITEM_RESULT ItemPool_Update(void)
{
    const float collect = g_Player->shot_type.item_collect_size;
    const VEC3 size = { collect, collect, 16.0f };
    int32_t first = 0;
    if (m_ClearAsked) {
        m_Items[m_ClearSlot].active = false;
        first = m_ClearSlot + 1;
        m_ClearAsked = false;
    } else {
        m_Amount = 0;
        m_Collected = false;
    }
    for (int32_t i = first; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items[i];
        item->drawn = false;
        if (!item->active || !M_Update(item)) {
            continue;
        }
        if (Player_TouchesCollectBox(item->pos, size)) {
            Replay_MarkEvent(REPLAY_EVENT_ITEM);
            m_Collected = true;
            if (M_Collect(item, i, &m_Amount)) {
                m_ClearAsked = true;
                m_ClearSlot = i;
                return (ITEM_RESULT) { .clear_bullets = true };
            }
            item->active = false;
            continue;
        }
        Timer_TickAt(&item->timer, GameTime_GetSpeed());
        Anm_Step(&item->vm);
        item->drawn = true;
    }
    if (m_Collected) {
        Sound_PlayEffect(SOUND_EFFECT_ITEM);
    }
    return (ITEM_RESULT) {};
}

void ItemPool_Spawn(const VEC3 pos, ITEM_TYPE type, const ITEM_STATE state)
{
    ITEM *item = &m_Items[m_Next];
    if (M_Power() >= M_FULL_POWER
        && (type == ITEM_POWER || type == ITEM_BIG_POWER)) {
        type = ITEM_CHERRY;
    }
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
        item->vm.z_write_off = true;
        item->full_value = false;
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
        ITEM *const item = &m_Items[i];
        if (item->active) {
            item->state = ITEM_HOMING;
            item->velocity = (VEC3) { 0.0f, M_RISE_SPEED, 0.0f };
        }
    }
}

static void M_DropPulled(void)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items[i];
        if (item->active && item->state == ITEM_HOMING) {
            item->state = ITEM_FALLING;
            item->velocity = (VEC3) { 0.0f, M_DROP_SPEED, 0.0f };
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
        M_DropPulled();
    } else {
        for (int32_t i = 0; i < 5; i++) {
            ItemPool_Spawn(pos, ITEM_FULL_POWER, ITEM_THROWN);
        }
    }
}

void ItemPool_Draw(void)
{
    ANM_DRAW draw = Anm_GetScreenDraw();
    draw.interpolate = true;
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Items[i];
        if (!item->drawn) {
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
                Anm_SetSprite(&item->vm, item->type + M_FIRST_MARKER);
                item->on_screen = false;
                item->vm.z_write_off = true;
            }
            int32_t alpha =
                255 - X87_Ftol((8.0f - item->pos.y) * 255.0f / 128.0f);
            if (alpha < 64) {
                alpha = 64;
            }
            item->vm.color =
                (item->vm.color & 0xffffffu) | (uint32_t)alpha << 24;
        } else if (!item->on_screen) {
            Anm_SetSprite(&item->vm, item->type + M_FIRST_SPRITE);
            item->on_screen = true;
            item->vm.color = COLOR_WHITE;
            item->vm.z_write_off = true;
        }
        Anm_Draw(&item->vm, &draw);
    }
}
