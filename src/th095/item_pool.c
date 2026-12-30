#include "th095/item_pool.h"

#include "th095/anm.h"
#include "th095/game_time.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/session.h"
#include "th095/sound.h"

#include "stg/chain.h"
#include "stg/random.h"

#include <string.h>

#define M_CALC_PRIORITY 15
#define M_DRAW_PRIORITY 16
#define M_ANM_SLOT PLAYER_EFFECT_ANM_SLOT
#define M_SCRIPT_ITEM 0x120
// An item waits 4 frames hidden, flies out slowing until frame 20, then
// homes in on Aya, 0.1 faster each frame up to 8.
#define M_LAUNCH_FRAMES 4
#define M_HOMING_FRAME 20
#define M_HOMING_ACCEL 0.1f
#define M_HOMING_MAX_SPEED 8.0f
// The launch velocity: x from -1 to 1, y from 2 to 4.
#define M_LAUNCH_SPREAD_X 1.0f
#define M_LAUNCH_RANGE_Y 2.0f
#define M_LAUNCH_SPEED_Y 2.0f

static ITEM_POOL m_Pool;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

const ITEM_POOL *const g_ItemPool = &m_Pool;

static void M_Fly(ITEM *const item)
{
    if (item->timer.current < M_HOMING_FRAME) {
        const float share = (float)M_HOMING_FRAME - (float)item->timer.current;
        item->pos.x += share * item->velocity.x / (float)M_HOMING_FRAME;
        item->pos.y += share * item->velocity.y / (float)M_HOMING_FRAME;
        item->pos.z += share * item->velocity.z / (float)M_HOMING_FRAME;
        return;
    }
    const VEC3 to_player = Vec3_Sub(g_Player->pos, item->pos);
    item->velocity = Vec3_Scale(Vec3_Normalize(to_player), item->homing_speed);
    item->pos = Vec3_Add(item->pos, item->velocity);
    if (item->homing_speed < M_HOMING_MAX_SPEED) {
        item->homing_speed += M_HOMING_ACCEL;
    }
}

static bool M_IsCollected(const ITEM *const item)
{
    const VEC3 min = Vec3_Sub(g_Player->pos, g_Player->item_box_size);
    const VEC3 max = Vec3_Add(g_Player->pos, g_Player->item_box_size);
    const VEC3 pos = item->pos;
    return !(min.x > pos.x || min.y > pos.y || max.x < pos.x || max.y < pos.y);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (Anm_IsPhotoCapturing() || Anm_IsPhotoTransition()) {
        return CHAIN_CONTINUE;
    }
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Pool.items[i];
        if (!item->active) {
            continue;
        }
        if (item->timer.current >= M_LAUNCH_FRAMES) {
            M_Fly(item);
            if (M_IsCollected(item)) {
                item->active = false;
                PlayerCamera_CollectItem();
                if (!g_Session->sounds_muted) {
                    Sound_PlayEffectAt(SOUND_EFFECT_ITEM, item->pos.x);
                }
                continue;
            }
            Anm_Step(&item->vm);
        }
        FrameTimer_Tick(&item->timer, GameTime_GetSpeed());
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Pool.items[i];
        if (!item->active || item->timer.current < M_LAUNCH_FRAMES) {
            continue;
        }
        item->vm.pos_offset = Player_ToScreen(item->pos);
        Anm_DrawSprite(&item->vm, Render_GetDraw());
    }
    return CHAIN_CONTINUE;
}

RESULT ItemPool_Register(void)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void ItemPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    memset(&m_Pool, 0, sizeof(m_Pool));
}

void ItemPool_Spawn(const VEC3 pos, const uint32_t color)
{
    for (int32_t i = 0; i < ITEM_COUNT; i++) {
        ITEM *const item = &m_Pool.items[i];
        if (item->active) {
            continue;
        }
        item->active = true;
        item->pos = pos;
        item->velocity.x = Random_F32Signed() * M_LAUNCH_SPREAD_X;
        item->velocity.y = Random_F32() * M_LAUNCH_RANGE_Y + M_LAUNCH_SPEED_Y;
        item->velocity.z = 0.0f;
        FrameTimer_Set(&item->timer, 0);
        item->homing_speed = 0.0f;
        Anm_StartScript(&item->vm, M_ANM_SLOT, M_SCRIPT_ITEM);
        item->vm.color = color;
        return;
    }
}
