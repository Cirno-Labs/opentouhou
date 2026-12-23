#include "th10/laser_pool.h"

#include "th10/anm.h"
#include "th10/bullet_pool.h"
#include "th10/game_time.h"
#include "th10/item_pool.h"
#include "th10/render.h"

#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 19
#define M_DRAW_PRIORITY 27
#define M_START_FRAMES 30
#define M_SPRITE_FLY 2
#define M_FLARE_SCRIPT 0x103 // plus the color
#define M_CANCEL_SCRIPT 17 // plus twice the color
#define M_CANCEL_STEP 12.0f
#define M_CANCEL_ITEM_SPEED 0.6f
#define M_PLAY_LEFT -192.0f
#define M_PLAY_RIGHT 192.0f
#define M_PLAY_TOP 0.0f
#define M_PLAY_BOTTOM 448.0f
// Moves a laser from play area to screen pixels as it is drawn.
#define M_SCREEN_X 224.0f
#define M_SCREEN_Y 16.0f

// The bullet.anm scripts of each type, the first of its colors, as
// bullet_pool's.
static const int32_t m_FirstScript[] = {
    0,   64,  80,  96,  112, 128, 144, 160, 176, 192, 208, 224, 275, 283,
    291, 299, 307, 347, 373, 315, 323, 331, 339, 240, 48,  374, 243,
};

static const VEC3 m_ScreenOffset = { M_SCREEN_X, M_SCREEN_Y, 0.0f };

static LASER_POOL m_Pool;
const LASER_POOL *const g_LaserPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static VEC3 M_Polar(const float angle, const float length)
{
    VEC3 out = {};
    X87_SinCosScale(angle, length, &out.x, &out.y);
    return out;
}

static bool M_IsOutside(const VEC3 pos, const float margin_x, float margin_y)
{
    return pos.x + margin_x <= M_PLAY_LEFT || pos.x - margin_x >= M_PLAY_RIGHT
        || pos.y + margin_y <= M_PLAY_TOP || pos.y - margin_y >= M_PLAY_BOTTOM;
}

// Starts script on vm and runs its first frame, drawn turned, with
// additive blending with additive. A beam sprite stands on its bottom edge,
// centered across.
static void M_StartSprite(
    ANM_VM *const vm, const int32_t script, const bool additive,
    const bool beam)
{
    Anm_StartScript(vm, BULLET_ANM_SLOT, script);
    vm->pending_interrupt = M_SPRITE_FLY;
    Anm_Step(vm);
    if (additive) {
        vm->blend_mode = (uint8_t)((vm->blend_mode & ~2u) | 1u);
    }
    if (beam) {
        vm->anchor_x = ANM_ANCHOR_CENTER;
        vm->anchor_y = ANM_ANCHOR_END;
    }
    vm->draw_mode = ANM_DRAW_MODE_ROTATED;
}

static void M_Unlink(LASER *const laser)
{
    if (laser->prev == nullptr) {
        m_Pool.first = laser->next;
    } else {
        laser->prev->next = laser->next;
    }
    if (laser->next == nullptr) {
        m_Pool.last = laser->prev;
    } else {
        laser->next->prev = laser->prev;
    }
    m_Pool.count--;
    Mem_Free(laser);
}

// Stretches the sprite over the laser and runs both sprites a frame.
static void M_StepSprites(LASER *const laser)
{
    ANM_VM *const vm = &laser->sprite;
    if (vm->sprite_data != nullptr) {
        vm->scale_x = laser->width / vm->sprite_data->height;
        vm->scale_y = laser->length / vm->sprite_data->width;
        vm->scale_changed = true;
    }
    Anm_Step(vm);
    if (laser->traveled == 0.0f) {
        Anm_Step(&laser->flare);
    }
}

// Runs a frame of a line laser. Returns false once it is to be freed.
static bool M_TickLine(LASER *const laser, const float speed)
{
    if (laser->length < laser->max_length) {
        laser->length += speed * laser->speed;
        if (laser->length > laser->max_length) {
            laser->length = laser->max_length;
        }
    } else {
        laser->traveled += speed * laser->speed;
        laser->pos = Vec3_Add(laser->pos, Vec3_Scale(laser->velocity, speed));
        const float reach = laser->traveled + laser->length;
        if (laser->distance > 0.0f && reach > laser->distance) {
            laser->length = laser->distance - laser->traveled;
            laser->max_length = laser->length;
            if (laser->length <= 0.0f) {
                return false;
            }
        }
    }
    if (laser->start_timer.current <= 0) {
        const VEC3 head =
            Vec3_Add(M_Polar(laser->angle, laser->length), laser->pos);
        const float w = laser->width;
        if (M_IsOutside(laser->pos, w, w) && M_IsOutside(head, w, w)) {
            return false;
        }
    } else {
        FrameTimer_Advance(&laser->start_timer, -1.0f, speed);
    }
    M_StepSprites(laser);
    return true;
}

// Moves a beam on to its next state once its timer reaches frames.
static bool M_BeamDone(LASER *const laser, const int32_t frames)
{
    if (laser->timer.current < frames) {
        return false;
    }
    FrameTimer_Set(&laser->timer, 0);
    return true;
}

// Runs a frame of a beam. Returns false once it is to be freed.
static bool M_TickBeam(LASER *const laser, const float speed)
{
    if (laser->length < laser->max_length) {
        laser->length += speed * laser->speed;
        if (laser->length > laser->max_length) {
            laser->length = laser->max_length;
        }
    }
    laser->angle = Angle_AddNormalize(laser->angle, speed * laser->turn_speed);
    laser->pos = Vec3_Add(laser->pos, Vec3_Scale(laser->velocity, speed));
    const float elapsed = laser->timer.elapsed;
    switch (laser->state) {
    case LASER_WAITING:
        if (M_BeamDone(laser, laser->wait_frames)) {
            laser->state = LASER_GROWING;
        }
        break;
    case LASER_GROWING:
        if (!M_BeamDone(laser, laser->grow_frames)) {
            laser->width =
                laser->target_width * elapsed / (float)laser->grow_frames;
            break;
        }
        laser->state = LASER_ON;
        laser->width = laser->target_width;
        [[fallthrough]];
    case LASER_ON:
        if (!M_BeamDone(laser, laser->hold_frames)) {
            break;
        }
        laser->state = LASER_SHRINKING;
        [[fallthrough]];
    case LASER_SHRINKING: {
        if (laser->timer.current >= laser->shrink_frames) {
            return false;
        }
        const float full = laser->target_width;
        const float shrunk = full * laser->timer.elapsed;
        laser->width = full - shrunk / (float)laser->shrink_frames;
        break;
    }
    default:
        break;
    }
    M_StepSprites(laser);
    return true;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    const float speed = GameTime_GetSpeed();
    LASER *next = m_Pool.first;
    while (next != nullptr) {
        LASER *const laser = next;
        next = laser->next;
        if (laser->cancelled != 0 && ++laser->cancelled >= 2) {
            M_Unlink(laser);
            continue;
        }
        if (laser->state == LASER_REMOVED) {
            M_Unlink(laser);
            continue;
        }
        bool alive = false;
        if (laser->kind == LASER_LINE) {
            alive = M_TickLine(laser, speed);
        } else {
            alive = M_TickBeam(laser, speed);
        }
        if (!alive) {
            M_Unlink(laser);
            continue;
        }
        FrameTimer_Tick(&laser->timer, speed);
    }
    return CHAIN_CONTINUE;
}

static void M_DrawSprite(ANM_VM *const vm, const VEC3 pos)
{
    vm->pos.x = pos.x + M_SCREEN_X;
    vm->pos.y = pos.y + M_SCREEN_Y;
    vm->pos.z = pos.z;
    Anm_DrawSprite(vm, Render_GetDraw());
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state == LASER_REMOVED) {
            continue;
        }
        laser->sprite.rotation.z =
            Angle_AddNormalize(laser->angle, MATH_PI / 2.0f);
        laser->sprite.rotation_changed = true;
        M_DrawSprite(&laser->sprite, laser->pos);
        if (laser->traveled == 0.0f) {
            M_DrawSprite(&laser->flare, laser->pos);
        }
    }
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    while (m_Pool.first != nullptr) {
        M_Unlink(m_Pool.first);
    }
    memset(&m_Pool, 0, sizeof(m_Pool));
}

RESULT LaserPool_Register(void)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    MUST(Anm_LoadCached(BULLET_ANM_SLOT, "bullet.anm"));
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void LaserPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
}

int32_t LaserPool_Spawn(const LASER_SPAWN *const spawn)
{
    if (m_Pool.count >= LASER_COUNT) {
        return 0;
    }
    if (++m_Pool.last_id == 0) {
        m_Pool.last_id = 1;
    }
    LASER *const laser = Mem_AllocZ(sizeof(*laser));
    laser->id = m_Pool.last_id;
    laser->prev = m_Pool.last;
    if (m_Pool.last == nullptr) {
        m_Pool.first = laser;
    } else {
        m_Pool.last->next = laser;
    }
    m_Pool.last = laser;
    m_Pool.count++;
    laser->kind = spawn->kind;
    laser->type = spawn->type;
    laser->color = spawn->color;
    laser->pos = spawn->pos;
    laser->angle = spawn->angle;
    laser->length = spawn->length;
    laser->max_length = spawn->max_length;
    FrameTimer_Reset(&laser->timer);
    const int32_t script = m_FirstScript[spawn->type] + spawn->color;
    M_StartSprite(&laser->sprite, script, spawn->additive, true);
    M_StartSprite(&laser->flare, spawn->color + M_FLARE_SCRIPT, true, false);
    if (spawn->kind == LASER_LINE) {
        laser->state = LASER_ON;
        FrameTimer_Set(&laser->start_timer, M_START_FRAMES);
        laser->speed = spawn->speed;
        laser->distance = spawn->distance;
        laser->width = spawn->width;
        laser->traveled = laser->length > 0.0f ? 0.01f : 0.0f;
        laser->velocity = M_Polar(laser->angle, laser->speed);
    } else {
        laser->state = LASER_WAITING;
        // A beam grows 8 a frame and starts 2 wide; scripts change both.
        laser->speed = 8.0f;
        laser->width = 2.0f;
        laser->velocity = spawn->velocity;
        laser->target_width = spawn->width;
        laser->turn_speed = spawn->turn_speed;
        laser->wait_frames = spawn->wait_frames;
        laser->grow_frames = spawn->grow_frames;
        laser->hold_frames = spawn->hold_frames;
        laser->shrink_frames = spawn->shrink_frames;
    }
    return laser->id;
}

LASER *LaserPool_Find(const int32_t id)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->id == id) {
            return laser;
        }
    }
    return nullptr;
}

// Cancels laser: lays cancel sprites every 12 along it, a beam's only in
// the play area, each dropping an item there with items. Returns how many
// it laid.
static int32_t M_Cancel(LASER *const laser, const bool items)
{
    const VEC3 half = M_Polar(laser->angle, M_CANCEL_STEP / 2.0f);
    VEC3 point = Vec3_Add(half, laser->pos);
    point.z = laser->pos.z;
    const VEC3 step = Vec3_Scale(half, 2.0f);
    int32_t count = 0;
    const int32_t script = laser->color * 2 + M_CANCEL_SCRIPT;
    float done = M_CANCEL_STEP / 2.0f;
    if (M_CANCEL_STEP < laser->length) {
        do {
            count++;
            const bool shown =
                laser->kind == LASER_LINE || !M_IsOutside(point, 16.0f, 16.0f);
            if (shown) {
                const ANM_ID id = Anm_Spawn(
                    ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, script, 0);
                ANM_VM *const vm = Anm_Find(id);
                if (vm != nullptr) {
                    vm->pos = Vec3_Add(point, m_ScreenOffset);
                }
                if (items && !M_IsOutside(point, 32.0f, 32.0f)) {
                    ItemPool_Spawn(
                        point, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI,
                        M_CANCEL_ITEM_SPEED);
                }
            }
            point.x += step.x;
            point.y += step.y;
            done += M_CANCEL_STEP;
        } while (done + M_CANCEL_STEP / 2.0f < laser->length);
    }
    laser->cancelled = 1;
    return count;
}

// Cancels the laser of id, if there is one. Returns how many cancel
// sprites it laid.
static int32_t M_CancelId(const int32_t id, const bool items)
{
    LASER *const laser = LaserPool_Find(id);
    return laser != nullptr ? M_Cancel(laser, items) : 0;
}

int32_t LaserPool_Cancel(const int32_t id)
{
    return M_CancelId(id, false);
}

int32_t LaserPool_CancelToItems(const int32_t id)
{
    return M_CancelId(id, true);
}

static void M_CancelAll(const bool items)
{
    LASER *next = m_Pool.first;
    while (next != nullptr) {
        LASER *const laser = next;
        next = laser->next;
        if (laser->state != LASER_REMOVED) {
            M_Cancel(laser, items);
        }
    }
}

void LaserPool_CancelAll(void)
{
    M_CancelAll(false);
}

void LaserPool_CancelAllToItems(void)
{
    M_CancelAll(true);
}

// Returns whether a circle at center of radius touches laser's box, from
// its start along its angle, length long and width wide.
static bool M_Touches(
    const LASER *const laser, const VEC3 center, const float radius)
{
    const VEC3 offset = Vec3_Sub(center, laser->pos);
    const float sine = X87_Sin(-laser->angle);
    const float cosine = X87_Cos(-laser->angle);
    const VEC3 local = {
        offset.x * cosine - sine * offset.y,
        sine * offset.x + cosine * offset.y,
        offset.z,
    };
    return !(local.x - radius > laser->length)
        && !(laser->width * 0.5f < local.y - radius)
        && !(local.x + radius < 0.0f)
        && !(laser->width * -0.5f > local.y + radius);
}

static int32_t M_ClearCircle(
    const VEC3 center, const float radius, const bool items)
{
    int32_t count = 0;
    LASER *next = m_Pool.first;
    while (next != nullptr) {
        LASER *const laser = next;
        next = laser->next;
        if (laser->state != LASER_REMOVED && M_Touches(laser, center, radius)) {
            count += M_Cancel(laser, items);
        }
    }
    return count;
}

int32_t LaserPool_ClearCircle(const VEC3 center, const float radius)
{
    return M_ClearCircle(center, radius, false);
}

int32_t LaserPool_ClearCircleToItems(const VEC3 center, const float radius)
{
    return M_ClearCircle(center, radius, true);
}
