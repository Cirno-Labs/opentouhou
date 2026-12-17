#include "th08/item_pool.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/spell_card.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <stdint.h>
#include <string.h>

// The scripts and sprites of the items in etama.anm, from its first.
#define M_FIRST_SCRIPT (EFFECT_FIRST_SCRIPT + 0x3d)
#define M_FIRST_SPRITE (EFFECT_FIRST_SCRIPT + 0xac)
#define M_FIRST_MARKER (EFFECT_FIRST_SCRIPT + 0xb6)
#define M_FULL_POWER 128
#define M_MIN_X -64.0f
#define M_MAX_X 448.0f
#define M_THROW_FRAMES 60
#define M_FALL_SPEED -2.2f
#define M_MAX_FALL_SPEED 3.0f
#define M_GRAVITY 0.03f
#define M_RISE_GRAVITY 0.05f
#define M_RISE_SPEED -0.5f
#define M_DROP_SPEED -0.9f
#define M_DYING_DROP_SPEED -0.7f
#define M_MAX_BOMBS 8
#define M_MAX_LIVES 8
#define M_TIME_ORB_GAUGE 111
#define M_TIME_ORB_MAX_SCORE 10000
#define M_TIME_ORB_MAX_SCORE_ITEMS 2000
#define M_YELLOW COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_LEVEL_UP_COLOR COLOR_ARGB(0xff, 0xff, 0xc0, 0xa0)
#define M_TIME_ORB_COLOR COLOR_ARGB(0xdf, 0xff, 0xff, 0xff)
#define M_TIME_ORB_QUOTA_COLOR COLOR_ARGB(0xdf, 0xff, 0xef, 0x80)

typedef enum {
    M_STEP_TOUCH,
    M_STEP_SKIP,
    M_STEP_GONE,
} M_STEP;

static const int32_t m_PowerLevels[] = {
    8, 24, 48, 80, 128, 999,
};

// Hold the point items total of each extend, after the last by 500 each.
static const int32_t m_ExtendItems[] = {
    100, 250, 500, 800, 1100, 9999,
};

static const int32_t m_ExtendItemsExtra[] = {
    200,
    666,
    9999,
};

static ITEM_POOL m_Items;
const ITEM_POOL *const g_ItemPool = &m_Items;

// Holds the item that asked for a bullet clear, which stays active until
// the update goes on after the clear, so that the clear's items cannot take
// its slot.
static ITEM *m_ClearItem;
// Holds the pickup sound of the whole update, across a clear.
static int32_t m_PickupSound;
// Counts down the frames that collected time orbs leave the gauge alone.
static TIMER m_GaugeHold;

static int32_t M_Power(void)
{
    return X87_Ftol(g_Session->player.power);
}

static bool M_IsRunning(const ANM_VM *const vm)
{
    return vm->script != nullptr && vm->pc >= 0;
}

static void M_Unlink(ITEM *const item)
{
    item->active = false;
    if (item->prev != nullptr) {
        item->prev->next = item->next;
    } else {
        m_Items.first = item->next;
    }
    if (item->next != nullptr) {
        item->next->prev = item->prev;
    }
    if (m_Items.last == item) {
        m_Items.last = item->prev;
    }
}

static void M_Append(ITEM *const item)
{
    item->prev = m_Items.last;
    item->next = nullptr;
    if (m_Items.last != nullptr) {
        m_Items.last->next = item;
    } else {
        m_Items.first = item;
    }
    m_Items.last = item;
}

static void M_ConvertPowerItems(const ITEM *const except)
{
    for (ITEM *item = m_Items.first; item != nullptr; item = item->next) {
        if (item == except
            || (item->type != ITEM_POWER && item->type != ITEM_BIG_POWER)) {
            continue;
        }
        if (item->velocity.y > M_RISE_SPEED) {
            item->velocity = (VEC3) { 0.0f, M_RISE_SPEED, 0.0f };
        }
        EffectPool_Spawn(EFFECT_EXPLOSION, item->pos, 1, COLOR_WHITE);
        item->type = ITEM_POWER_POINT;
        Anm_StartScript(&item->vm, M_FIRST_SCRIPT + ITEM_POWER_POINT);
    }
}

static void M_FillPower(void)
{
    Session_SetPower((float)M_FULL_POWER);
    Session_DrawChecksumKeys();
}

// Adds amount power. Returns whether the bullets clear as the power fills:
// outside a spell card.
static bool M_AddPower(const ITEM *const item, const int32_t amount)
{
    int32_t level = 0;
    while (M_Power() >= m_PowerLevels[level]) {
        level++;
    }
    const int32_t previous_level = level;
    Session_AddPower(amount);
    bool clear = false;
    if (M_Power() >= M_FULL_POWER) {
        M_FillPower();
        clear = !g_SpellCard->active;
        Gui_ShowFullPowerPopup();
        M_ConvertPowerItems(item);
    }
    Gui_RedrawPower(2);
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

// Returns the score of a point item at its height: full above the item
// line, else half of it, less a thousandth of it per whole pixel below the
// line.
static int32_t M_PointValue(const ITEM *const item)
{
    const int32_t max = g_Session->player.max_point_value;
    const float line = g_Player->shot_type.item_line;
    if (item->full_value || item->pos.y < line) {
        return max;
    }
    return max / 2 - X87_Ftol(item->pos.y - line) * (max / 1000);
}

static int32_t M_NextExtendItems(const int32_t extends)
{
    const int32_t last = (int32_t)ARRAY_SIZE(m_ExtendItems) - 1;
    if (g_Session->run.difficulty < DIFFICULTY_EXTRA) {
        if (extends <= last) {
            return m_ExtendItems[extends];
        }
        return (extends - last) * 500 + m_ExtendItems[last];
    }
    if (extends < (int32_t)ARRAY_SIZE(m_ExtendItemsExtra)) {
        return m_ExtendItemsExtra[extends];
    }
    return 99999;
}

static void M_AddLifeOrBomb(void)
{
    if (X87_Ftol(g_Session->player.lives) < M_MAX_LIVES) {
        Session_AddLives(1);
        Gui_RedrawLives(2);
    } else if (X87_Ftol(g_Session->player.bombs) < M_MAX_BOMBS) {
        Session_AddBombs(1);
        Gui_RedrawBombs(2);
    } else {
        return;
    }
    Sound_PlayEffect(SOUND_EFFECT_EXTEND);
    Session_AddRank(200);
}

// Scores the point value, doubled at SESSION_GAUGE_LOW1, and wins every
// extend that the point items total reaches.
static void M_CollectPoint(ITEM *const item)
{
    const int32_t max = g_Session->player.max_point_value;
    int32_t amount = M_PointValue(item);
    amount -= amount % 10;
    if (Session_IsGaugeAt(SESSION_GAUGE_LOW1)) {
        amount += amount;
    }
    Ascii_AddPopup(item->pos, amount, amount >= max ? M_YELLOW : COLOR_WHITE);
    if (amount >= max) {
        item->full_value = true;
    }
    Session_AddScore(amount);
    Session_AddPointItem();
    Gui_RedrawPoints(2);
    Session_AddRank(amount >= max ? 10 : 3);
    if (g_Session->player.extends >= 0) {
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
    Session_DrawChecksumKeys();
}

// Scores a tenth of the point value, doubled at SESSION_GAUGE_LOW1.
static void M_CollectPowerPoint(ITEM *const item)
{
    int32_t max = g_Session->player.max_point_value / 10;
    max -= max % 10;
    int32_t amount = M_PointValue(item) / 10;
    amount -= amount % 10;
    if (Session_IsGaugeAt(SESSION_GAUGE_LOW1)) {
        amount += amount;
    }
    Ascii_AddPopup(item->pos, amount, amount >= max ? M_YELLOW : COLOR_WHITE);
    Session_AddScore(amount);
    if (amount >= max) {
        item->full_value = true;
    }
}

// Returns whether the bullets clear: even during a spell card, unlike for
// a power item.
static bool M_CollectFullPower(const ITEM *const item)
{
    const bool clear = M_Power() < M_FULL_POWER;
    if (clear) {
        Gui_ShowFullPowerPopup();
        Sound_PlayEffect(SOUND_EFFECT_POWER_UP);
        Ascii_AddPopup(item->pos, -1, M_LEVEL_UP_COLOR);
        M_ConvertPowerItems(item);
    }
    M_FillPower();
    Session_AddScore(1000);
    Ascii_AddPopup(item->pos, 1000, COLOR_WHITE);
    Gui_RedrawPower(2);
    return clear;
}

static void M_CollectStar(const ITEM *const item)
{
    int32_t amount = 100;
    if (!g_Player->state.bomb_started) {
        amount = g_Session->player.graze_total / 40 * 10 + 300;
        if (amount <= 0) {
            amount = 10;
        }
    }
    Ascii_AddPopup2(item->pos, amount, COLOR_WHITE);
    Session_AddScore(amount);
}

// Scores by the point items, adds a time orb and moves the gauge towards
// the youkai while focused, else towards the human.
static void M_CollectTimeOrb(const ITEM *const item)
{
    int32_t amount = 100;
    if (!g_Player->state.bomb_started) {
        if (g_Session->player.point_items >= M_TIME_ORB_MAX_SCORE_ITEMS) {
            amount = M_TIME_ORB_MAX_SCORE;
        } else {
            amount = g_Session->player.point_items_total / 2 * 10;
            if (amount < 100) {
                amount = 100;
            }
        }
    }
    const bool short_of_quota =
        g_Session->night.time_orbs < g_Session->night.time_orbs_needed;
    Ascii_AddPopup2(
        item->pos, amount,
        short_of_quota ? M_TIME_ORB_COLOR : M_TIME_ORB_QUOTA_COLOR);
    Gui_RedrawTimeOrbs(2);
    Session_AddScore(amount);
    Session_AddTimeOrbs(1);
    SpellCard_AddBonus(8000);
    if (m_GaugeHold.current == 0) {
        const bool focused = g_Player->move.focused != 0;
        Session_AddGauge(focused ? M_TIME_ORB_GAUGE : -M_TIME_ORB_GAUGE, false);
    }
}

// Collects item. Returns whether it filled the power in a way that clears
// the bullets.
static bool M_Collect(ITEM *const item)
{
    switch (item->type) {
    case ITEM_POWER:
        bool clear = false;
        if (M_Power() < M_FULL_POWER) {
            Session_SetPowerItemCombo(0);
            clear = M_AddPower(item, 1);
        }
        Session_AddRank(1);
        return clear;
    case ITEM_POINT:
        M_CollectPoint(item);
        return false;
    case ITEM_POWER_POINT:
        M_CollectPowerPoint(item);
        return false;
    case ITEM_BIG_POWER:
        return M_Power() < M_FULL_POWER && M_AddPower(item, 8);
    case ITEM_BOMB:
        if (X87_Ftol(g_Session->player.bombs) < M_MAX_BOMBS) {
            Session_AddBombs(1);
            Gui_RedrawBombs(2);
        }
        Session_AddRank(5);
        return false;
    case ITEM_LIFE:
        M_AddLifeOrBomb();
        return false;
    case ITEM_FULL_POWER:
        return M_CollectFullPower(item);
    case ITEM_STAR:
        M_CollectStar(item);
        return false;
    case ITEM_TIME_ORB:
        M_CollectTimeOrb(item);
        return false;
    default:
        return false;
    }
}

static bool M_IsDying(void)
{
    return g_Player->state.value == PLAYER_DYING;
}

static void M_DropWhileDying(ITEM *const item)
{
    item->state = ITEM_FALLING;
    item->velocity = (VEC3) { 0.0f, M_DYING_DROP_SPEED, 0.0f };
}

static bool M_IsPulled(const ITEM *const item)
{
    if (item->state == ITEM_HOMING) {
        return true;
    }
    const uint8_t character = g_Session->run.character;
    return g_Player->pos.y < g_Player->shot_type.item_line
        && (M_Power() >= M_FULL_POWER || g_Player->move.focused != 0
            || character == SHOT_TYPE_MAGIC_TEAM
            || character == SHOT_TYPE_MARISA);
}

// Moves item for this frame at speed, the item speed of the shot type at
// the game speed. Returns whether to test the collect box, to skip it, or
// that the item fell out of the bottom of the play area, which frees it.
static M_STEP M_Move(ITEM *const item, const float speed)
{
    const float game_speed = GameTime_GetSpeed();
    switch (item->state) {
    case ITEM_THROWN:
        if (item->timer.current < M_THROW_FRAMES) {
            const float t =
                Timer_GetFloat(&item->timer) / (float)M_THROW_FRAMES;
            const VEC3 to = Vec3_Scale(item->target, t);
            const VEC3 from = Vec3_Scale(item->velocity, 1.0f - t);
            item->pos = Vec3_Add(to, from);
            return M_STEP_TOUCH;
        }
        if (item->timer.current == M_THROW_FRAMES) {
            item->velocity = (VEC3) {};
            item->state = ITEM_FALLING;
        }
        break;
    case ITEM_RISING:
        item->velocity.y += M_RISE_GRAVITY * game_speed;
        if (item->velocity.y > 0.0f || g_Player->shots.fire_timer.current < 0) {
            item->state = ITEM_HOMING;
        }
        if (M_IsDying()) {
            M_DropWhileDying(item);
        }
        break;
    case ITEM_BURST:
        item->velocity.y += M_RISE_GRAVITY * game_speed;
        item->pos = Vec3_Add(item->pos, Vec3_Scale(item->velocity, speed));
        if (item->velocity.y <= 0.0f) {
            return M_STEP_SKIP;
        }
        // Moves a second time in this frame, as homing.
        item->state = ITEM_HOMING;
        if (M_IsDying()) {
            M_DropWhileDying(item);
        }
        break;
    default:
        if (!M_IsPulled(item)) {
            item->velocity.x = 0.0f;
            item->velocity.z = 0.0f;
            if (item->velocity.y < M_FALL_SPEED) {
                item->velocity.y = M_FALL_SPEED;
            }
            break;
        }
        if (M_IsDying() || g_Player->state.value == PLAYER_RESPAWNING) {
            item->velocity.y = M_DYING_DROP_SPEED;
            item->state = ITEM_FALLING;
            break;
        }
        const float angle = Player_GetAngleFrom(item->pos);
        X87_SinCosScale(
            angle, g_Player->shot_type.item_pull_speed, &item->velocity.x,
            &item->velocity.y);
        item->state = ITEM_HOMING;
        item->pos = Vec3_Add(item->pos, Vec3_Scale(item->velocity, game_speed));
        return M_STEP_TOUCH;
    }
    item->pos = Vec3_Add(item->pos, Vec3_Scale(item->velocity, speed));
    if (item->state == ITEM_FALLING
        && g_Playfield->area.height + 16.0f <= item->pos.y) {
        Session_SubRank(3);
        return M_STEP_GONE;
    }
    if (item->velocity.y < M_MAX_FALL_SPEED) {
        item->velocity.y += M_GRAVITY * speed;
    } else {
        item->velocity.y = M_MAX_FALL_SPEED;
    }
    return M_STEP_TOUCH;
}

void ItemPool_Reset(void)
{
    memset(&m_Items, 0, sizeof(m_Items));
    m_ClearItem = nullptr;
    m_PickupSound = 0;
    memset(&m_GaugeHold, 0, sizeof(m_GaugeHold));
}

ITEM_RESULT ItemPool_Update(void)
{
    const float collect = g_Player->shot_type.item_collect_size;
    const VEC3 size = { collect, collect, 16.0f };
    const SHOT_TYPE *const shot_type = g_Player->move.focused != 0
        ? &g_Player->shot_type_focused
        : &g_Player->shot_type;
    const float speed = shot_type->item_speed * GameTime_GetSpeed();
    ITEM *item = m_Items.first;
    if (m_ClearItem != nullptr) {
        M_Unlink(m_ClearItem);
        item = m_ClearItem->next;
        m_ClearItem = nullptr;
    } else {
        m_Items.active_count = 0;
        m_PickupSound = 0;
    }
    while (item != nullptr) {
        m_Items.active_count++;
        const M_STEP step = M_Move(item, speed);
        if (step == M_STEP_GONE) {
            M_Unlink(item);
            item = item->next;
            continue;
        }
        if (step == M_STEP_TOUCH && item->state != ITEM_RISING
            && Player_TouchesCollectBox(item->pos, size)) {
            const bool clear = M_Collect(item);
            if (m_PickupSound <= SOUND_EFFECT_ITEM) {
                m_PickupSound =
                    item->full_value ? SOUND_EFFECT_ITEM_1 : SOUND_EFFECT_ITEM;
            }
            if (clear) {
                m_ClearItem = item;
                return (ITEM_RESULT) { .clear_bullets = true };
            }
            M_Unlink(item);
            item = item->next;
            continue;
        }
        Timer_TickAt(&item->timer, GameTime_GetSpeed());
        if (M_IsRunning(&item->vm)) {
            Anm_Step(&item->vm);
        }
        item = item->next;
    }
    if (m_PickupSound != 0) {
        Sound_PlayEffect(m_PickupSound);
    }
    if (m_GaugeHold.current != 0) {
        Timer_SubAt(&m_GaugeHold, 1, GameTime_GetSpeed());
        if (m_GaugeHold.current <= 0) {
            Timer_Set(&m_GaugeHold, 0);
        }
    }
    return (ITEM_RESULT) {};
}

void ItemPool_HoldGauge(const int32_t frames)
{
    Timer_Set(&m_GaugeHold, frames);
}

void ItemPool_Spawn(const VEC3 pos, ITEM_TYPE type, ITEM_STATE state)
{
    if (pos.x < M_MIN_X || pos.x > M_MAX_X) {
        return;
    }
    if (M_Power() >= M_FULL_POWER
        && (type == ITEM_POWER || type == ITEM_BIG_POWER)) {
        type = ITEM_POWER_POINT;
    }
    if (type == ITEM_TIME_ORB) {
        state = ITEM_RISING;
    } else if (type == ITEM_GRAZE_TIME_ORB) {
        state = ITEM_BURST;
        type = ITEM_TIME_ORB;
    }
    ITEM *item = &m_Items.slots[m_Items.next_slot];
    for (int32_t tries = 0; tries < ITEM_COUNT; tries++) {
        m_Items.next_slot++;
        if (item->active) {
            if (m_Items.next_slot >= ITEM_COUNT) {
                m_Items.next_slot = 0;
                item = m_Items.slots;
            } else {
                item++;
            }
            if (type == ITEM_TIME_ORB) {
                return;
            }
            continue;
        }
        if (m_Items.next_slot >= ITEM_COUNT) {
            m_Items.next_slot = 0;
        }
        item->active = true;
        item->pos = pos;
        item->velocity = (VEC3) { 0.0f, M_FALL_SPEED, 0.0f };
        item->type = (int8_t)type;
        item->state = (int8_t)state;
        Timer_Set(&item->timer, 0);
        if (state == ITEM_THROWN) {
            item->target.x = Random_F32InRange(288.0f) + 48.0f;
            item->target.y = Random_F32InRange(192.0f) - 64.0f;
            item->target.z = 0.0f;
            item->velocity = item->pos;
        } else if (state == ITEM_RISING || state == ITEM_BURST) {
            item->velocity.y = -2.0f - Random_F32InRange(0.2f);
            item->velocity.x = Random_F32SignedInRange(0.6f);
            if (M_IsDying()) {
                item->state = ITEM_FALLING;
                item->velocity = (VEC3) { 0.0f, M_DROP_SPEED, 0.0f };
            }
        }
        Anm_StartScript(&item->vm, M_FIRST_SCRIPT + (int32_t)type);
        item->vm.color = COLOR_WHITE;
        item->vm.z_write_off = true;
        item->full_value = false;
        item->on_screen = true;
        M_Append(item);
        return;
    }
}

void ItemPool_CollectAll(void)
{
    for (ITEM *item = m_Items.first; item != nullptr; item = item->next) {
        item->state = ITEM_HOMING;
        item->velocity = (VEC3) { 0.0f, M_RISE_SPEED, 0.0f };
    }
}

void ItemPool_RecycleCollected(void)
{
    for (ITEM *item = m_Items.first; item != nullptr; item = item->next) {
        if (item->state == ITEM_HOMING) {
            item->state = ITEM_FALLING;
            item->velocity = (VEC3) { 0.0f, M_DROP_SPEED, 0.0f };
        }
    }
}

void ItemPool_Draw(void)
{
    const ANM_DRAW draw = Playfield_GetDraw();
    for (ITEM *item = m_Items.first; item != nullptr; item = item->next) {
        item->vm.pos = (VEC3) {
            g_Playfield->area.x + item->pos.x,
            g_Playfield->area.y + item->pos.y,
            0.15f,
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
