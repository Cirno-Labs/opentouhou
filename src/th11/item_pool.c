#include "th11/item_pool.h"

#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/enemy/ecl/file.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/playfield.h"
#include "th11/popup_pool.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <limits.h>
#include <string.h>

#define M_CALC_PRIORITY 21
#define M_DRAW_PRIORITY 25
#define M_FIRST_SCRIPT 0x60
#define M_FLASH_SCRIPT 0x73
#define M_FIRST_SPRITE 0x158
#define M_FIRST_MARKER 0x161
#define M_GRAVITY 0.03f
#define M_SEEK_SPEEDUP 0.2f
#define M_MAX_SEEK_SPEED 12.0f
#define M_BOTTOM 472.0f
#define M_COLLECT_LINE 128.0f
#define M_HALF_WIDTH 192.0f
#define M_POPUP_WHITE 0xffffffffu
#define M_POPUP_YELLOW 0xffffff00u
#define M_POPUP_PALE_YELLOW 0xffffff40u
#define M_POPUP_RED 0xffff4040u
#define M_POPUP_GREEN 0xff00ff00u
#define M_DEATH_ITEM_COUNT 7

static ITEM_POOL m_Pool;
const ITEM_POOL *const g_ItemPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static PLAYER_MOVEMENT *m_Movement;
static const ITEM_PLAYER *m_Player;
static bool m_BlocksUpdates;
static bool m_HidesItems;

static int32_t M_Add(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left + (uint32_t)right);
}

static int32_t M_Multiply(const int32_t left, const int32_t right)
{
    return (int32_t)((uint32_t)left * (uint32_t)right);
}

static int32_t M_Truncate(const double value)
{
    if (!(value >= INT32_MIN && value < 2147483648.0)) {
        return INT32_MIN;
    }
    return (int32_t)value;
}

static void M_StartVm(ITEM *const item, const int32_t script)
{
    Anm_StartScript(&item->vm, ECL_ANM_SLOT_BULLET, script);
}

static void M_SetPolar(ITEM *const item, const float angle, const float speed)
{
    X87_SinCosScale(angle, speed, &item->velocity.x, &item->velocity.y);
}

static void M_Start(ITEM *const item, const VEC3 pos)
{
    item->pos = pos;
    item->velocity.z = 0.0f;
    FrameTimer_Reset(&item->timer);
}

static void M_Flash(const VEC3 pos)
{
    Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, ECL_ANM_SLOT_BULLET, M_FLASH_SCRIPT, 22,
        Playfield_ToScreen(pos));
}

static ITEM *M_FindFree(void)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        if (m_Pool.items[i].state == ITEM_FREE) {
            return &m_Pool.items[i];
        }
    }
    return nullptr;
}

static bool M_IsPower(const ITEM_TYPE type)
{
    return type == ITEM_POWER || type == ITEM_BIG_POWER
        || type == ITEM_BOSS_POWER || type == ITEM_BOSS_BIG_POWER;
}

static void M_SpawnCancel(const VEC3 pos, const float angle, const float speed)
{
    const int32_t slot = m_Pool.next_cancel;
    ITEM *const item = &m_Pool.cancel_items[slot];
    m_Pool.cancel_count = M_Add(m_Pool.cancel_count, 1);
    if (item->state == ITEM_FREE) {
        const int32_t count = m_Pool.cancel_count;
        if (count >= 1024) {
            item->delay = slot % 32 + 16;
        } else if (count >= 512) {
            item->delay = slot % 16 + 8;
        } else if (count >= 256) {
            item->delay = slot % 8 + 4;
        } else {
            item->delay = slot % 4;
        }
        item->state = ITEM_WAITING;
        item->type = ITEM_CANCEL;
        item->sprite_type = ITEM_CANCEL;
        M_SetPolar(item, angle, speed);
        M_Start(item, pos);
    }
    m_Pool.next_cancel = M_Add(slot, 1) % ITEM_CANCEL_COUNT;
}

static void M_ConvertPowerItems(void)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Pool.items[i];
        if (item->state == ITEM_FREE || !M_IsPower(item->type)) {
            continue;
        }
        item->state = ITEM_FREE;
        ItemPool_Spawn(
            item->pos, ITEM_SMALL_POINT_VALUE, M_POPUP_WHITE, -MATH_HALF_PI,
            2.2f);
        M_Flash(item->pos);
    }
}

static bool M_IsInBox(
    const VEC3 pos, const VEC3 *const minimum, const VEC3 *const maximum)
{
    const float lower_x = pos.x - 0.0f;
    const float lower_y = pos.y - 0.0f;
    const float upper_x = pos.x + 0.0f;
    const float upper_y = pos.y + 0.0f;
    return !(
        minimum->x > upper_x || minimum->y > upper_y || maximum->x < lower_x
        || maximum->y < lower_y);
}

static PLAYER_MODE M_PlayerMode(void)
{
    return (PLAYER_MODE)*m_Player->mode;
}

static void M_Move(ITEM *const item)
{
    const float scale = GameTime_GetSpeed();
    const VEC3 movement = {
        item->velocity.x * scale,
        item->velocity.y * scale,
        item->velocity.z * scale,
    };
    item->pos.x += movement.x;
    item->pos.y += movement.y;
    item->pos.z += movement.z;
}

static void M_Seek(ITEM *const item)
{
    const float dx = m_Movement->pos.x - item->pos.x;
    const float dy = m_Movement->pos.y - item->pos.y;
    const float angle =
        dx == 0.0f && dy == 0.0f ? MATH_HALF_PI : X87_Atan2(dy, dx);
    M_SetPolar(item, angle, item->speed);
    const double scale = GameTime_GetSpeed();
    const VEC3 movement = item->state == ITEM_SEEKING
        ? (VEC3) {
            (float)(item->velocity.x * scale),
            (float)(item->velocity.y * scale),
            (float)(item->velocity.z * scale),
        }
        : (VEC3) {
            item->velocity.x * (float)scale,
            item->velocity.y * (float)scale,
            item->velocity.z * (float)scale,
        };
    item->pos.x = movement.x + item->pos.x;
    item->pos.y = movement.y + item->pos.y;
    item->pos.z += movement.z;
    if (item->speed < M_MAX_SEEK_SPEED) {
        item->speed = (float)(item->speed + (double)M_SEEK_SPEEDUP);
    }
    if (M_PlayerMode() == PLAYER_MODE_HIT) {
        item->state = ITEM_FALLING;
        item->velocity.x = 0.0f;
        item->velocity.y = 0.0f;
    }
}

static void M_StartSeeking(ITEM *const item)
{
    item->speed = m_Player->attraction_speed;
    item->state = ITEM_SEEKING;
    M_Seek(item);
}

static bool M_MoveItem(ITEM *const item)
{
    switch (item->state) {
    case ITEM_FALLING: {
        const bool below_line = !(m_Movement->pos.y < M_COLLECT_LINE);
        const PLAYER_MODE mode = M_PlayerMode();
        if (!((mode == PLAYER_MODE_DYING || mode == PLAYER_MODE_HIT
               || (item->timer.current < 40 && below_line)
               || (g_Session->gauge.value < SESSION_GAUGE_FULL && below_line))
              && !Gui_IsMsgRunning())) {
            M_StartSeeking(item);
            return true;
        }
        M_Move(item);
        item->velocity.y = item->velocity.y + GameTime_GetSpeed() * M_GRAVITY;
        if (item->velocity.y >= 0.0f) {
            item->velocity.x = 0.0f;
        }
        if (item->velocity.y > 2.0f) {
            item->velocity.y = 2.0f;
        }
        if (item->pos.y > M_BOTTOM) {
            item->state = ITEM_FREE;
            return false;
        }
        return true;
    }
    case ITEM_LAUNCHED:
        M_Move(item);
        item->velocity.y = item->velocity.y + GameTime_GetSpeed() * M_GRAVITY;
        if (item->velocity.y >= 0.0f) {
            M_StartSeeking(item);
            return true;
        }
        if (item->pos.y > M_BOTTOM) {
            item->state = ITEM_FREE;
            Session_AddRank(-4);
            return false;
        }
        return true;
    case ITEM_SEEKING:
    case ITEM_ATTRACTED:
        M_Seek(item);
        return true;
    default:
        return true;
    }
}

static bool M_AddPower(const int32_t amount)
{
    const bool capped = g_Session->player.power < g_Session->player.power_max
        && M_Add(g_Session->player.power, amount) > g_Session->player.power_max;
    const bool crossed = Session_AddPower(amount);
    if (capped) {
        Gui_ShowFullPowerBanner();
    }
    return crossed;
}

static void M_AddLife(void)
{
    if (Session_AddLife()) {
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        Gui_ShowExtendBanner();
    }
    Gui_RefreshLives();
}

static void M_AddLifeFragment(void)
{
    if (g_Session->player.lives >= SESSION_LIVES_MAX) {
        Session_AddLifeFragment();
        return;
    }
    const bool awarded = Session_AddLifeFragment();
    if (awarded) {
        Sound_PlayEffect(SOUND_EFFECT_EXTEND);
        Gui_ShowExtendBanner();
        Gui_RefreshLives();
    }
    Gui_RefreshLives();
}

static int32_t M_GetPointValue(void)
{
    const bool full = g_Session->gauge.value >= SESSION_GAUGE_FULL;
    const int32_t percent =
        full ? 100 : M_Multiply(g_Session->gauge.value, 100) / 10000;
    int32_t collisions = g_Session->graze / 100;
    if (collisions >= 899) {
        collisions = 899;
    }
    int32_t base = g_Session->point.value / 100;
    base -= base % 10;
    int32_t value = M_Multiply(M_Add(percent, collisions), base) / 100;
    value = value / 10 * 10;
    if (!full && value <= 0) {
        value = 10;
    }
    return value;
}

static bool M_Collect(const ITEM *const item)
{
    bool filled = false;
    switch (item->type) {
    case ITEM_FULL_POWER:
    case ITEM_POWER:
    case ITEM_BOSS_POWER: {
        const int32_t amount =
            item->type == ITEM_FULL_POWER ? g_Session->player.power_max : 1;
        if (!M_AddPower(amount)) {
            break;
        }
        Player_RefreshOptions(m_Movement);
        PopupPool_Show(-1, item->pos, M_POPUP_PALE_YELLOW);
        Sound_PlayEffectAt(SOUND_EFFECT_POWER_UP, item->pos.x);
        filled = g_Session->player.power >= g_Session->player.power_max;
        Session_AddRank(12);
        break;
    }
    case ITEM_BIG_POWER:
    case ITEM_BOSS_BIG_POWER:
        if (M_AddPower(g_Session->player.power_unit)) {
            Player_RefreshOptions(m_Movement);
            Sound_PlayEffectAt(SOUND_EFFECT_POWER_UP, item->pos.x);
            PopupPool_Show(-1, item->pos, M_POPUP_PALE_YELLOW);
            Session_AddRank(24);
            filled = g_Session->player.power >= g_Session->player.power_max;
        } else {
            PopupPool_Show(g_Session->player.power / 2, item->pos, M_POPUP_RED);
        }
        break;
    case ITEM_POINT: {
        const int32_t value = M_GetPointValue();
        const uint32_t color = g_Session->gauge.value >= SESSION_GAUGE_FULL
            ? M_POPUP_YELLOW
            : M_POPUP_WHITE;
        PopupPool_Show(value, item->pos, color);
        Session_AddPoints(value);
        break;
    }
    case ITEM_POINT_VALUE: {
        const int32_t difficulty = g_Session->run.difficulty;
        const int32_t value =
            difficulty >= DIFFICULTY_EASY && difficulty < DIFFICULTY_COUNT
            ? 10000
            : 5000;
        PopupPool_Show(value / 100, item->pos, M_POPUP_GREEN);
        Session_AddPointValue(value);
        break;
    }
    case ITEM_SMALL_POINT_VALUE:
        PopupPool_Show(10, item->pos, M_POPUP_GREEN);
        Session_AddPointValue(1000);
        break;
    case ITEM_CANCEL:
        Session_AddPointValue(10);
        Session_AddPoints(10);
        break;
    case ITEM_LIFE_FRAGMENT:
        M_AddLifeFragment();
        Session_AddRank(256);
        break;
    case ITEM_LIFE:
        M_AddLife();
        Session_AddRank(256);
        break;
    }
    return filled;
}

static bool M_UpdateItem(ITEM *const item)
{
    if (item->state == ITEM_WAITING) {
        item->delay = M_Add(item->delay, -1);
        if (item->delay < 0) {
            item->state = ITEM_LAUNCHED;
            M_StartVm(item, M_FIRST_SCRIPT + item->type);
        }
        return false;
    }
    if (!M_MoveItem(item)) {
        return false;
    }
    if (M_PlayerMode() != PLAYER_MODE_DYING) {
        if (M_IsInBox(
                item->pos, m_Player->collect_min, m_Player->collect_max)) {
            const bool filled = M_Collect(item);
            item->state = ITEM_FREE;
            Sound_PlayEffectAt(SOUND_EFFECT_ITEM, item->pos.x);
            return filled;
        }
        if (item->state != ITEM_ATTRACTED && item->state != ITEM_SEEKING) {
            const bool focused =
                (g_PlayButtons->word & BUTTONS_MASK_focus) != 0;
            if (M_IsInBox(
                    item->pos,
                    focused ? m_Player->focused_min : m_Player->attract_min,
                    focused ? m_Player->focused_max : m_Player->attract_max)) {
                item->speed = (float)(m_Player->attraction_speed / 3.0);
                item->state = ITEM_ATTRACTED;
            }
        }
    }
    Anm_Step(&item->vm);
    FrameTimer_Tick(&item->timer, GameTime_GetSpeed());
    m_Pool.active_count = M_Add(m_Pool.active_count, 1);
    return false;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    if (m_BlocksUpdates || m_HidesItems) {
        return CHAIN_CONTINUE;
    }
    m_Pool.cancel_count = 0;
    m_Pool.active_count = 0;
    bool filled = false;
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        if (m_Pool.items[i].state != ITEM_FREE) {
            filled |= M_UpdateItem(&m_Pool.items[i]);
        }
    }
    for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
        if (m_Pool.cancel_items[i].state != ITEM_FREE) {
            filled |= M_UpdateItem(&m_Pool.cancel_items[i]);
        }
    }
    if (filled) {
        M_ConvertPowerItems();
    }
    return CHAIN_CONTINUE;
}

static void M_DrawItem(ITEM *const item)
{
    ANM_VM *const vm = &item->vm;
    vm->pos = Playfield_ToScreen(item->pos);
    if (vm->pos.y < 8.0f) {
        const float distance = (float)(vm->pos.y - 8.0);
        vm->pos.y = 24.0f;
        const uint32_t alpha = distance >= 32.0f
            ? 0xffu
            : (uint8_t)M_Truncate(distance / 32.0 * 255.0);
        vm->color = (vm->color & 0x00ffffffu) | alpha << 24;
        const int32_t sprite = M_FIRST_MARKER + item->sprite_type;
        if (vm->sprite != sprite + 1) {
            Anm_SetSpriteFrom(vm, ECL_ANM_SLOT_BULLET, sprite);
        }
    } else {
        const int32_t sprite = M_FIRST_SPRITE + item->sprite_type;
        if (vm->sprite != sprite + 1) {
            Anm_SetSpriteFrom(vm, ECL_ANM_SLOT_BULLET, sprite);
            vm->color |= 0xff000000u;
        }
    }
    Anm_DrawSprite(vm, Render_GetDraw());
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (!m_HidesItems) {
        for (int32_t i = 0; i < ITEM_COUNT; i++) {
            if (m_Pool.items[i].state != ITEM_FREE) {
                M_DrawItem(&m_Pool.items[i]);
            }
        }
        for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
            if (m_Pool.cancel_items[i].state != ITEM_FREE) {
                M_DrawItem(&m_Pool.cancel_items[i]);
            }
        }
    }
    return CHAIN_CONTINUE;
}

static void M_Delete(void *const arg)
{
    Chain_Remove(&m_DrawElem);
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        Anm_InitVm(&m_Pool.items[i].vm);
    }
    for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
        Anm_InitVm(&m_Pool.cancel_items[i].vm);
    }
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Movement = nullptr;
    m_Player = nullptr;
    m_BlocksUpdates = false;
    m_HidesItems = false;
}

RESULT ItemPool_Register(
    PLAYER_MOVEMENT *const movement, const ITEM_PLAYER *const player)
{
    ItemPool_Remove();
    FAIL_IF(
        movement == nullptr || player == nullptr,
        "item player owners are missing");
    FAIL_IF(
        movement->shot_type == nullptr || movement->primary == nullptr,
        "item movement is not initialized");
    FAIL_IF(
        player->collect_min == nullptr || player->collect_max == nullptr
            || player->attract_min == nullptr || player->attract_max == nullptr
            || player->focused_min == nullptr || player->focused_max == nullptr,
        "item player bounds are missing");
    FAIL_IF(player->mode == nullptr, "item player mode is missing");
    const ANM_FILE *const file = Anm_GetFile(ECL_ANM_SLOT_BULLET);
    FAIL_IF(
        file == nullptr
            || file->sprite_count <= M_FIRST_MARKER + ITEM_SMALL_POINT_VALUE
            || file->script_count <= M_FLASH_SCRIPT,
        "item animations are missing from bullet.anm");
    for (int32_t type = ITEM_POWER; type <= ITEM_SMALL_POINT_VALUE; type++) {
        FAIL_IF(
            file->scripts[M_FIRST_SCRIPT + type].count == 0,
            "item script %d is missing from bullet.anm", M_FIRST_SCRIPT + type);
    }
    FAIL_IF(
        file->scripts[M_FLASH_SCRIPT].count == 0,
        "item flash script is missing from bullet.anm");
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Movement = movement;
    m_Player = player;
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    m_CalcElem.disabled = true;
    m_CalcElem.deleted = M_Delete;
    RESULT result = Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
    if (!IS_OK(result)) {
        ItemPool_Remove();
        return result;
    }
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_DrawElem.disabled = true;
    result = Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
    if (!IS_OK(result)) {
        ItemPool_Remove();
    }
    return result;
}

void ItemPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void ItemPool_Reset(void)
{
    // The original zeroes the items, VMs and all, when a cleared stage hands
    // its pools to the next one. The next cancel slot stays.
    memset(m_Pool.items, 0, sizeof(m_Pool.items));
    memset(m_Pool.cancel_items, 0, sizeof(m_Pool.cancel_items));
}

void ItemPool_SetEnabled(const bool enabled)
{
    m_CalcElem.disabled = !enabled;
    m_DrawElem.disabled = !enabled;
}

void ItemPool_SetGameState(const bool blocks_updates, const bool hides_items)
{
    m_BlocksUpdates = blocks_updates;
    m_HidesItems = hides_items;
}

void ItemPool_Spawn(
    VEC3 pos, ITEM_TYPE type, const uint32_t color, const float angle,
    const float speed)
{
    ASSERT(m_Player != nullptr);
    if (type == ITEM_CANCEL) {
        M_SpawnCancel(pos, angle, speed);
        return;
    }
    ITEM *const item = M_FindFree();
    if (item == nullptr) {
        return;
    }
    item->state = ITEM_FALLING;
    if (pos.x <= -M_HALF_WIDTH) {
        pos.x = -M_HALF_WIDTH;
    } else if (pos.x >= M_HALF_WIDTH) {
        pos.x = M_HALF_WIDTH;
    }
    M_SetPolar(item, angle, speed);
    M_Start(item, pos);
    if (g_Session->player.power >= g_Session->player.power_max
        && M_IsPower(type)) {
        type = ITEM_SMALL_POINT_VALUE;
    }
    if (type == ITEM_LIFE_FRAGMENT) {
        M_Flash(item->pos);
        Sound_PlayEffect(SOUND_EFFECT_BONUS_2);
    }
    item->type = type;
    item->sprite_type = type;
    if (type == ITEM_BOSS_POWER) {
        item->sprite_type = ITEM_POWER;
    } else if (type == ITEM_BOSS_BIG_POWER) {
        item->sprite_type = ITEM_BIG_POWER;
    }
    M_StartVm(item, M_FIRST_SCRIPT + item->sprite_type);
    item->vm.color = color;
}

void ItemPool_Attract(void)
{
    ASSERT(m_Player != nullptr);
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Pool.items[i];
        if (item->state == ITEM_FALLING) {
            item->speed = m_Player->attraction_speed;
            item->state = ITEM_SEEKING;
        }
    }
    for (int32_t i = 0; i < ITEM_CANCEL_COUNT; i++) {
        ITEM *const item = &m_Pool.cancel_items[i];
        if (item->state == ITEM_FALLING) {
            item->speed = m_Player->attraction_speed;
            item->state = ITEM_SEEKING;
        }
    }
}

void ItemPool_DropDeathItems(const VEC3 pos, const int32_t previous_power)
{
    ITEM_TYPE types[M_DEATH_ITEM_COUNT] = {
        ITEM_POWER, ITEM_POWER, ITEM_POWER, ITEM_POWER,
        ITEM_POWER, ITEM_POWER, ITEM_POWER,
    };
    const int32_t unit = g_Session->player.power_unit;
    if (g_Session->player.lives <= 0) {
        types[3] = ITEM_FULL_POWER;
    } else if (previous_power >= M_Multiply(unit, 7)) {
        for (int32_t i = 0; i < M_DEATH_ITEM_COUNT; i++) {
            types[i] = ITEM_BIG_POWER;
        }
    } else if (previous_power >= M_Multiply(unit, 6)) {
        types[6] = types[5] = types[0] = types[1] = types[4] = types[2] =
            ITEM_BIG_POWER;
    } else if (previous_power >= M_Multiply(unit, 5)) {
        types[5] = types[3] = types[1] = types[4] = types[2] = ITEM_BIG_POWER;
    } else if (previous_power >= M_Multiply(unit, 4)) {
        types[5] = types[1] = types[4] = types[2] = ITEM_BIG_POWER;
    } else if (
        previous_power >= M_Multiply(unit, 3) || g_Session->player.lives < 3) {
        types[5] = types[3] = types[1] = ITEM_BIG_POWER;
    } else {
        types[4] = types[2] = ITEM_BIG_POWER;
    }
    const float dy = (float)(pos.y - 224.0) - pos.y;
    const float angle =
        dy == 0.0f && -pos.x == 0.0f ? MATH_HALF_PI : X87_Atan2(dy, -pos.x);
    for (int32_t i = 0; i < M_DEATH_ITEM_COUNT; i++) {
        const float direction =
            i * MATH_PI / 28.0f + angle - MATH_PI_RATIO(1, 8);
        ItemPool_Spawn(pos, types[i], 0xffffff, direction, 3.0f);
    }
}
