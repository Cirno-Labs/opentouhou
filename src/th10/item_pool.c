#include "th10/item_pool.h"

#include "th10/anm.h"
#include "th10/bomb.h"
#include "th10/buttons.h"
#include "th10/effect_pool.h"
#include "th10/frame_timer.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/player.h"
#include "th10/playfield.h"
#include "th10/render.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 21
#define M_DRAW_PRIORITY 25
#define M_FIRST_SCRIPT 374
#define M_BOSS_POWER_SCRIPT 375
#define M_BOSS_BIG_POWER_SCRIPT 378
#define M_FLASH_SCRIPT 393
#define M_FIRST_SPRITE 343
#define M_FIRST_MARKER 352
#define M_HALF_WIDTH 192.0f
#define M_BOTTOM 472.0f
#define M_COLLECT_LINE 128.0f
#define M_FULL_VALUE_LINE 144.0f
#define M_PLAY_AREA_HEIGHT 448.0f
#define M_GRAVITY 0.03f
#define M_MAX_FALL_SPEED 2.0f
#define M_MAX_SEEK_SPEED 12.0f
#define M_SEEK_SPEEDUP 0.2f
#define M_CONVERT_SPEED 2.2f
#define M_MARKER_LINE 8.0f
#define M_MARKER_Y 24.0f
#define M_MARKER_FADE 32.0f
#define M_SOUND_COLLECT 20
#define M_SOUND_POWER_UP 29
// The colours of the popups that collected items show.
#define M_POPUP_WHITE 0xffffffffu
#define M_POPUP_YELLOW 0xffffff00u
#define M_POPUP_PALE_YELLOW 0xffffff40u // a dash for a new power level
#define M_POPUP_RED 0xffff4040u // half the power, without a new level
#define M_POPUP_GREEN 0xff00ff00u
#define M_SOUND_LIFE 44
#define M_DEATH_ITEM_COUNT 7
#define M_DEATH_ITEM_REACH 224.0f // above the position, where the fan aims
#define M_DEATH_ITEM_SPREAD MATH_PI_RATIO(1, 28)
#define M_DEATH_ITEM_START MATH_PI_RATIO(1, 8)
#define M_DEATH_ITEM_SPEED 3.0f
#define M_DEATH_ITEM_COLOR 0xffffff

static ITEM_POOL m_Pool;
const ITEM_POOL *const g_ItemPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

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

// Starts the flash of a converted item at pos.
static void M_Flash(const int32_t script, const VEC3 pos)
{
    Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, EFFECT_POOL_SLOT, script, 0,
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

// Returns the type that an item of type drops as at full power.
static ITEM_TYPE M_AtFullPower(const ITEM_TYPE type)
{
    switch (type) {
    case ITEM_BOSS_POWER:
    case ITEM_BOSS_BIG_POWER:
        return ITEM_FULL_POWER_POINT;
    case ITEM_POWER:
    case ITEM_BIG_POWER:
        return ITEM_SMALL_FAITH;
    default:
        return type;
    }
}

static void M_SpawnCancel(const VEC3 pos, const float angle, const float speed)
{
    const int32_t slot = m_Pool.next_cancel;
    ITEM *const item = &m_Pool.cancel_items[slot];
    const int32_t count = ++m_Pool.cancel_count;
    if (item->state == ITEM_FREE) {
        if (count >= 1024) {
            item->delay = slot % 32 + 16;
        } else if (count >= 512) {
            item->delay = slot % 16 + 8;
        } else if (count >= 256) {
            item->delay = slot % 8 + 4;
        } else {
            item->delay = slot % 4;
        }
        item->type = ITEM_CANCEL;
        item->sprite_type = ITEM_CANCEL;
        item->state = ITEM_WAITING;
        M_SetPolar(item, angle, speed);
        M_Start(item, pos);
    }
    m_Pool.next_cancel = (slot + 1) % ITEM_CANCEL_COUNT;
}

void ItemPool_Spawn(
    const VEC3 pos, ITEM_TYPE type, const uint32_t color, const float angle,
    const float speed)
{
    if (type == ITEM_CANCEL) {
        M_SpawnCancel(pos, angle, speed);
        return;
    }
    ITEM *const item = M_FindFree();
    if (item == nullptr) {
        return;
    }
    item->state = ITEM_FALLING;
    VEC3 start = pos;
    start.x = CLAMP(start.x, -M_HALF_WIDTH, M_HALF_WIDTH);
    M_SetPolar(item, angle, speed);
    M_Start(item, start);
    if (g_Session->player.power >= SESSION_POWER_MAX) {
        type = M_AtFullPower(type);
    }
    // The original tests the type that the slot held before.
    if (item->type == ITEM_FAITH) {
        M_Flash(M_FLASH_SCRIPT, start);
    }
    item->type = type;
    item->sprite_type = type;
    int32_t script = M_FIRST_SCRIPT + type;
    if (type == ITEM_BOSS_POWER) {
        item->sprite_type = ITEM_POWER;
        script = M_BOSS_POWER_SCRIPT;
    } else if (type == ITEM_BOSS_BIG_POWER) {
        item->sprite_type = ITEM_BIG_POWER;
        script = M_BOSS_BIG_POWER_SCRIPT;
    }
    Anm_StartScript(&item->vm, EFFECT_POOL_SLOT, script);
    item->vm.color = color;
}

void ItemPool_DropDeathItems(const VEC3 pos)
{
    const float angle = X87_Atan2(-M_DEATH_ITEM_REACH, -pos.x);
    for (int32_t i = 0; i < M_DEATH_ITEM_COUNT; i++) {
        const float direction =
            ((float)i * M_DEATH_ITEM_SPREAD + angle) - M_DEATH_ITEM_START;
        const ITEM_TYPE type = i % 2 == 1 ? ITEM_BIG_POWER : ITEM_POWER;
        ItemPool_Spawn(
            pos, type, M_DEATH_ITEM_COLOR, direction, M_DEATH_ITEM_SPEED);
    }
}

// Turns the power items into ITEM_SMALL_FAITH, thrown up where they were.
static void M_ConvertPowerItems(void)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Pool.items[i];
        if (item->state == ITEM_FREE
            || (item->type != ITEM_POWER && item->type != ITEM_BIG_POWER)) {
            continue;
        }
        item->state = ITEM_FREE;
        ItemPool_Spawn(
            item->pos, ITEM_SMALL_FAITH, 0xffffffff, -MATH_HALF_PI,
            M_CONVERT_SPEED);
        M_Flash(M_FLASH_SCRIPT, item->pos);
    }
}

static bool M_IsInBox(const VEC3 pos, const PLAYER_BOX *const box)
{
    return !(
        box->min.x > pos.x || box->min.y > pos.y || box->max.x < pos.x
        || box->max.y < pos.y);
}

static void M_Move(ITEM *const item)
{
    const float speed = GameTime_GetSpeed();
    item->pos.x += item->velocity.x * speed;
    item->pos.y += item->velocity.y * speed;
    item->pos.z += item->velocity.z * speed;
}

// Pulls the item down. Returns whether it stopped rising.
static bool M_Fall(ITEM *const item)
{
    item->velocity.y += GameTime_GetSpeed() * M_GRAVITY;
    return item->velocity.y >= 0.0f;
}

static void M_StartSeeking(ITEM *const item)
{
    item->speed = g_Player->item_speed;
    item->state = ITEM_SEEKING;
}

// Flies the item to the player, faster each frame, and lets it fall where
// it is once the player is hit.
static void M_Seek(ITEM *const item)
{
    const float dx = g_Player->pos.x - item->pos.x;
    const float dy = g_Player->pos.y - item->pos.y;
    const float angle =
        dy == 0.0f && dx == 0.0f ? MATH_HALF_PI : X87_Atan2(dy, dx);
    M_SetPolar(item, angle, item->speed);
    M_Move(item);
    if (item->speed < M_MAX_SEEK_SPEED) {
        item->speed += M_SEEK_SPEEDUP;
    }
    if (g_Player->state == PLAYER_HIT) {
        item->state = ITEM_FALLING;
        item->velocity.x = 0.0f;
        item->velocity.y = 0.0f;
    }
}

// Moves the item. Returns false once it left the bottom of the play area.
static bool M_MoveItem(ITEM *const item)
{
    switch (item->state) {
    case ITEM_FALLING: {
        const PLAYER_STATE state = g_Player->state;
        if ((state != PLAYER_DYING && state != PLAYER_HIT
             && g_Player->pos.y < M_COLLECT_LINE)
            || g_Bomb->running) {
            M_StartSeeking(item);
            M_Seek(item);
            return true;
        }
        M_Move(item);
        if (M_Fall(item)) {
            item->velocity.x = 0.0f;
        }
        if (item->velocity.y > M_MAX_FALL_SPEED) {
            item->velocity.y = M_MAX_FALL_SPEED;
        }
        return item->pos.y <= M_BOTTOM;
    }
    case ITEM_LAUNCHED:
        M_Move(item);
        if (M_Fall(item)) {
            M_StartSeeking(item);
            M_Seek(item);
            return true;
        }
        if (item->pos.y > M_BOTTOM) {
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

// Returns the score of a point item: in full (faith * 10) above the line
// at y 144, down to 5000 less than half of it at the bottom.
static int32_t M_PointValue(int32_t *const rank)
{
    const int32_t faith = g_Session->faith.value;
    if (g_Player->pos.y < M_FULL_VALUE_LINE) {
        *rank = 8;
        const int32_t value = faith * 10;
        return value - value % 10;
    }
    const float scale = (g_Player->pos.y - M_FULL_VALUE_LINE)
        / (M_PLAY_AREA_HEIGHT - M_FULL_VALUE_LINE);
    const int32_t penalty = (int32_t)(scale * ((float)faith * 0.5f - 5000.0f));
    int32_t value = faith * 10 / 2 - penalty;
    *rank = 1;
    return value - value % 10;
}

// Adds amount to the power and refreshes the options on a new level. Power
// that goes past full shows the full power banner; power that lands on full
// exactly shows none. Returns whether the power filled.
static bool M_AddPower(
    const ITEM *const item, const int32_t amount, const int32_t rank)
{
    const int32_t power = g_Session->player.power;
    const bool past_full =
        power < SESSION_POWER_MAX && power + amount > SESSION_POWER_MAX;
    const bool level = Session_AddPower(amount);
    if (past_full) {
        Gui_ShowFullPowerBanner();
    }
    if (!level) {
        Gui_ShowPopup(g_Session->player.power / 2, item->pos, M_POPUP_RED);
        return false;
    }
    Player_RefreshPower();
    Gui_ShowPopup(-1, item->pos, M_POPUP_PALE_YELLOW);
    Sound_PlayEffectAt(M_SOUND_POWER_UP, item->pos.x);
    Session_AddRank(rank);
    return g_Session->player.power >= SESSION_POWER_MAX;
}

static int32_t M_FaithValue(void)
{
    switch (g_Session->run.difficulty) {
    case DIFFICULTY_HARD:
        return 8000;
    case DIFFICULTY_LUNATIC:
    case DIFFICULTY_EXTRA:
        return 10000;
    default:
        return 5000;
    }
}

// Gives what the item gives. Returns whether the power filled.
static bool M_Collect(const ITEM *const item)
{
    const float speed = GameTime_GetSpeed();
    bool filled = false;
    int32_t rank = 8;
    switch (item->type) {
    case ITEM_POWER:
    case ITEM_BOSS_POWER:
        filled = M_AddPower(item, 1, 12);
        Session_HoldFaith(60, speed);
        break;
    case ITEM_BIG_POWER:
    case ITEM_BOSS_BIG_POWER:
        filled = M_AddPower(item, 20, 24);
        Session_HoldFaith(20, speed);
        break;
    case ITEM_POINT: {
        const int32_t value = M_PointValue(&rank);
        const uint32_t color = g_Player->pos.y < M_FULL_VALUE_LINE
            ? M_POPUP_YELLOW
            : M_POPUP_WHITE;
        Gui_ShowPopup(value, item->pos, color);
        Session_AddRank(rank);
        Session_AddPoints(value);
        Session_HoldFaith(100, speed);
        break;
    }
    case ITEM_FULL_POWER_POINT: {
        const int32_t value = g_Session->faith.value * 10;
        Gui_ShowPopup(value, item->pos, M_POPUP_YELLOW);
        Session_AddRank(rank);
        Session_AddPoints(value);
        Session_HoldFaith(100, speed);
        break;
    }
    case ITEM_FAITH: {
        const int32_t value = M_FaithValue();
        Gui_ShowPopup(value, item->pos, M_POPUP_GREEN);
        Session_AddFaith(value);
        Session_HoldFaith(120, speed);
        break;
    }
    case ITEM_CANCEL:
        Session_AddFaith(10);
        Session_HoldFaith(3, speed);
        Session_AddPoints(10);
        break;
    case ITEM_SMALL_FAITH:
        Gui_ShowPopup(100, item->pos, M_POPUP_GREEN);
        Session_AddFaith(100);
        Session_HoldFaith(60, speed);
        break;
    case ITEM_LIFE:
        if (Session_AddLives(1)) {
            Sound_PlayEffect(M_SOUND_LIFE);
            Gui_ShowExtendBanner();
        }
        Session_AddRank(256);
        break;
    }
    Sound_PlayEffectAt(M_SOUND_COLLECT, item->pos.x);
    return filled;
}

static bool M_IsAttracted(const ITEM *const item)
{
    if (item->state == ITEM_ATTRACTED || item->state == ITEM_SEEKING) {
        return false;
    }
    const bool focused = (g_PlayButtons->word & BUTTONS_MASK_focus) != 0;
    const PLAYER_BOX *const box =
        focused ? &g_Player->box.attract_focused : &g_Player->box.attract;
    return M_IsInBox(item->pos, box);
}

// Runs the item for a frame. Returns whether the power filled.
static bool M_UpdateItem(ITEM *const item)
{
    if (item->state == ITEM_WAITING) {
        if (--item->delay < 0) {
            item->state = ITEM_LAUNCHED;
            Anm_StartScript(
                &item->vm, EFFECT_POOL_SLOT, M_FIRST_SCRIPT + item->type);
        }
        return false;
    }
    if (!M_MoveItem(item)) {
        item->state = ITEM_FREE;
        return false;
    }
    if (g_Player->state != PLAYER_DYING) {
        if (M_IsInBox(item->pos, &g_Player->box.collect)) {
            item->state = ITEM_FREE;
            return M_Collect(item);
        }
        if (M_IsAttracted(item)) {
            item->state = ITEM_ATTRACTED;
            item->speed = g_Player->item_speed * (1.0f / 3.0f);
        }
    }
    Anm_Step(&item->vm);
    FrameTimer_Tick(&item->timer, GameTime_GetSpeed());
    m_Pool.active_count++;
    return false;
}

void ItemPool_Update(void)
{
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
}

static void M_DrawItem(ITEM *const item)
{
    ANM_VM *const vm = &item->vm;
    vm->pos = Playfield_ToScreen(item->pos);
    // The original (0x0041b8e0) tests for the sprite after the one it sets,
    // so it sets the sprite, and below the line the full alpha, every frame.
    if (vm->pos.y >= M_MARKER_LINE) {
        const int32_t sprite = M_FIRST_SPRITE + item->sprite_type;
        if (vm->sprite != sprite + 1) {
            Anm_SetSprite(vm, sprite);
            vm->color |= 0xff000000u;
        }
    } else {
        // The original fades by the distance below the line, which is
        // negative: the alpha takes the low byte of a negative number.
        const float distance = vm->pos.y - M_MARKER_LINE;
        vm->pos.y = M_MARKER_Y;
        const uint32_t alpha = distance < M_MARKER_FADE
            ? (uint8_t)(int64_t)(distance / M_MARKER_FADE * 255.0f)
            : 0xff;
        vm->color = (vm->color & 0x00ffffffu) | alpha << 24;
        const int32_t sprite = M_FIRST_MARKER + item->sprite_type;
        if (vm->sprite != sprite + 1) {
            Anm_SetSprite(vm, sprite);
        }
    }
    Anm_DrawSprite(vm, Render_GetDraw());
}

void ItemPool_Draw(void)
{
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

void ItemPool_Reset(void)
{
    memset(m_Pool.items, 0, sizeof(m_Pool.items));
    memset(m_Pool.cancel_items, 0, sizeof(m_Pool.cancel_items));
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    ItemPool_Update();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    ItemPool_Draw();
    return CHAIN_CONTINUE;
}

RESULT ItemPool_Register(void)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    return OK;
}

void ItemPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}
