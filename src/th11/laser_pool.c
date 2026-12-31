#include "th11/laser_pool.h"

#include "th11/angle.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/item_pool.h"
#include "th11/playfield.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define M_CALC_PRIORITY 19
#define M_DRAW_PRIORITY 27
#define M_MIN_PIECE 24.0f
#define M_FIRST_ID 0x10000
#define M_GRAZE_SCRIPT 156
#define M_GRAZE_INTERVAL 3
#define M_AIM_THRESHOLD MATH_PI_RATIO(1, 64)

typedef struct {
    bool circle;
    VEC3 center;
    VEC3 low;
    VEC3 high;
    float radius_squared;
} M_CUT;

static const int32_t m_GrazeValues[10] = {
    500, 400, 300, 200, 200, 500, 400, 300, 200, 200,
};

static LASER_POOL m_Pool;
const LASER_POOL *const g_LaserPool = &m_Pool;

static const LASER_INPUT *m_Input;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

static VEC3 M_Polar(const float angle, const float length)
{
    VEC3 value = {};
    X87_SinCosScale(angle, length, &value.x, &value.y);
    return value;
}

static bool M_Outside(const VEC3 point, const float x, const float y)
{
    return point.x + x <= -192.0 || point.x - x >= 192.0 || point.y + y <= 0.0
        || point.y - y >= 448.0;
}

static bool M_OutsideWide(const VEC3 point, const double margin)
{
    return point.x + margin <= -192.0 || point.x - margin >= 192.0
        || point.y + margin <= 0.0 || point.y - margin >= 448.0;
}

static float M_AngleToPlayer(const VEC3 pos)
{
    const float x = m_Input->player_pos->x - pos.x;
    const float y = m_Input->player_pos->y - pos.y;
    return x == 0.0f && y == 0.0f ? MATH_HALF_PI : X87_Atan2(y, x);
}

static float M_Difference(const float target, const float current)
{
    if (target - current > MATH_PI) {
        return (float)(target - (current + (double)MATH_TWO_PI));
    }
    if (current - target > MATH_PI) {
        return (float)(target - (current - (double)MATH_TWO_PI));
    }
    return target - current;
}

static void M_PlaySound(const int32_t sound)
{
    if (sound >= 0) {
        Sound_PlayEffect(sound);
    }
}

static void M_Effect(const int32_t script, const VEC3 pos)
{
    Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, script, 22,
        Playfield_ToScreen(pos));
}

static void M_Item(const VEC3 pos)
{
    ItemPool_Spawn(pos, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI, 0.6f);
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
    Anm_InitVm(&laser->sprite);
    Anm_InitVm(&laser->flare);
    Mem_Free(laser);
}

static int32_t M_Transform(ANM_VM *const vm, const int32_t sprite)
{
    const LASER *const laser =
        (const LASER *)((const char *)vm - offsetof(LASER, sprite));
    const BULLET_TYPE *const type = &g_BulletTypes[laser->type];
    return type->sprites[0] < 0 //
        ? sprite
        : type->sprites[sprite + laser->color * 3];
}

static void M_StartSprites(LASER *const laser)
{
    ANM_VM *const body = &laser->sprite;
    Anm_InitVm(body);
    body->transform_sprite = M_Transform;
    Anm_ChangeScript(body, BULLET_ANM_SLOT, g_BulletTypes[laser->type].script);
    body->pending_interrupt = 2;
    Anm_Step(body);
    const uint32_t additive =
        laser->kind == LASER_LINE ? LASER_LINE_ADDITIVE : LASER_BEAM_ADDITIVE;
    if ((laser->spawn.flags & additive) != 0) {
        body->blend_mode = ANM_BLEND_ADD;
    }
    body->anchor_x = ANM_ANCHOR_CENTER;
    body->anchor_y = ANM_ANCHOR_END;
    body->draw_mode = ANM_DRAW_MODE_ROTATED;
    Anm_StartScript(&laser->flare, BULLET_ANM_SLOT, laser->color + 47);
    laser->flare.pending_interrupt = 2;
    Anm_Step(&laser->flare);
    laser->flare.blend_mode = ANM_BLEND_ADD;
    laser->flare.draw_mode = ANM_DRAW_MODE_ROTATED;
}

static VEC3 M_RotatePoint(
    const VEC3 pos, const VEC3 origin, const float angle, const bool wide_y)
{
    const VEC3 delta = Vec3_Sub(pos, origin);
    const float sine = X87_Sin(-angle);
    const float cosine = X87_Cos(-angle);
    return (VEC3) {
        delta.x * cosine - sine * delta.y,
        wide_y //
            ? (float)((double)(delta.x * sine) + delta.y * cosine)
            : delta.y * cosine + delta.x * sine,
        delta.z,
    };
}

static bool M_Separated(
    const VEC3 low, const VEC3 high, const float width, const float length)
{
    return low.x > length || low.y > width * 0.5 || high.x < 0.0f
        || high.y < -width * 0.5;
}

static int32_t M_PlayerOverlap(
    const VEC3 pos, const float angle, const float width, const float length)
{
    const VEC3 center = M_RotatePoint(*m_Input->player_pos, pos, angle, false);
    const VEC3 half = *m_Input->player_half_size;
    const VEC3 outer = {
        (float)(half.x * 16.0),
        (float)(half.y * 16.0),
        (float)(half.z * 16.0),
    };
    if (M_Separated(
            Vec3_Sub(center, outer), Vec3_Add(center, outer), width, length)) {
        return 0;
    }
    const bool separated = M_Separated(
        Vec3_Sub(center, half), Vec3_Add(center, half), width, length);
    return separated ? 2 : 1;
}

static int32_t M_CheckPlayer(
    const VEC3 pos, const float angle, const float width, const float length)
{
    const int32_t result = M_PlayerOverlap(pos, angle, width, length);
    if (result != 1) {
        return result;
    }
    if ((m_Input->hud_blocked != nullptr && *m_Input->hud_blocked)
        || *m_Input->player_mode == PLAYER_MODE_DYING
        || *m_Input->player_mode == PLAYER_MODE_HIT
        || *m_Input->player_mode == PLAYER_MODE_CLEARING
        || (*m_Input->player_flags & PLAYER_FLAG_SPARED) != 0
        || *m_Input->invulnerable_frames > 0) {
        return 0;
    }
    m_Input->begin_collision();
    return 1;
}

static void M_Graze(const LASER *const laser)
{
    ASSERT(
        g_Session->run.difficulty >= 0
        && g_Session->run.difficulty < DIFFICULTY_COUNT);
    M_Effect(M_GRAZE_SCRIPT, *m_Input->player_pos);
    Sound_PlayEffectAt(SOUND_EFFECT_GRAZE, laser->pos.x);
    Session_AddGauge(
        m_GrazeValues
            [g_Session->run.difficulty
             + (laser->kind == LASER_BEAM ? DIFFICULTY_COUNT : 0)]);
    Session_AddGraze();
}

// A line laser runs the bullet commands with these differences:
// - Of the moving behaviors, only ACCELERATE, TURN and BOUNCE move the
//   laser. The others only set their running bit, which holds back later
//   commands.
// - TURN turns by args[0] as it is, with no angle sentinels.
// - BOUNCE takes one bounce off its frames in the commands, so that the
//   bounced piece, which copies them, bounces once fewer.
// - CHANGE_TYPE starts the type's script plus the color, without remapping
//   the sprites.
// - STORE sets the id of the laser.
// - CANCEL sets LASER_WAITING and leaves the laser in place.
static void M_RunCommands(LASER *const laser)
{
    while (laser->next_command < BULLET_COMMAND_COUNT) {
        const int32_t index = laser->next_command;
        BULLET_COMMAND *const command = &laser->spawn.commands[index];
        const uint32_t flag = command->flag;
        if (flag == 0 || (command->concurrent == 0 && laser->running != 0)) {
            return;
        }
        switch (flag) {
        case BULLET_FLAG_NOP:
            laser->next_command = index + 1;
            continue;
        case BULLET_FLAG_START_FAST:
            laser->running |= flag;
            FrameTimer_Set(&laser->start_fast_timer, 0);
            break;
        case BULLET_FLAG_ACCELERATE:
            laser->running |= flag;
            laser->accelerate.speed = command->args[0];
            laser->accelerate.angle = command->args[1] <= -990.0 //
                ? laser->angle
                : command->args[1] >= 990.0 //
                    ? M_AngleToPlayer(laser->pos)
                    : command->args[1];
            FrameTimer_Set(&laser->accelerate.timer, 0);
            laser->accelerate.frames = command->frames;
            laser->accelerate.accel =
                M_Polar(laser->accelerate.angle, laser->accelerate.speed);
            if (index != 0) {
                M_PlaySound(laser->spawn.command_sound);
            }
            break;
        case BULLET_FLAG_CURVE:
            laser->running |= flag;
            laser->curve.speed = command->args[0];
            laser->curve.angle = command->args[1];
            laser->curve.frames = command->frames;
            FrameTimer_Set(&laser->curve.timer, 0);
            if (index != 0) {
                M_PlaySound(laser->spawn.command_sound);
            }
            break;
        case BULLET_FLAG_TURN:
        case BULLET_FLAG_TURN_AT_PLAYER:
        case BULLET_FLAG_TURN_TO:
            laser->running |= flag;
            laser->turn.angle = command->args[0];
            laser->turn.speed =
                command->args[1] > -999.0 ? command->args[1] : laser->speed;
            FrameTimer_Reset(&laser->turn.timer);
            laser->turn.frames = command->frames;
            laser->turn.max = command->count;
            laser->turn.count = 0;
            break;
        case BULLET_FLAG_BOUNCE:
            if (command->frames <= 0) {
                break;
            }
            laser->running |= flag;
            laser->bounce.speed =
                command->args[0] >= 0.0f ? command->args[0] : laser->speed;
            command->frames--;
            laser->bounce.frames = command->frames;
            laser->bounce.count = 0;
            laser->bounce.sides = (uint32_t)command->count;
            break;
        case BULLET_FLAG_COUNTDOWN:
            laser->countdown = command->frames;
            break;
        case BULLET_FLAG_CHANGE_TYPE:
            Anm_StartScript(
                &laser->sprite, BULLET_ANM_SLOT,
                (int32_t)((uint32_t)g_BulletTypes[command->frames].script
                          + (uint32_t)command->count));
            break;
        case BULLET_FLAG_WAIT:
            laser->running |= flag;
            FrameTimer_Set(&laser->wait_timer, command->frames);
            break;
        case BULLET_FLAG_CANCEL:
            laser->state = LASER_WAITING;
            break;
        case BULLET_FLAG_PLAY_SOUND:
            Sound_PlayEffectAt(command->frames, laser->pos.x);
            laser->next_command = index + 1;
            continue;
        case BULLET_FLAG_WRAP_X:
        case BULLET_FLAG_WRAP_Y:
            laser->running |= flag;
            FrameTimer_Set(&laser->wrap_timer, command->frames);
            break;
        case BULLET_FLAG_STORE:
            laser->id = command->frames;
            laser->next_command = index + 1;
            continue;
        case BULLET_FLAG_JUMP:
            laser->next_command = command->frames;
            continue;
        case BULLET_FLAG_HOME:
            laser->running |= flag;
            laser->home.rate = command->args[0];
            laser->home.angle = command->args[1];
            laser->home.frames = command->frames;
            FrameTimer_Set(&laser->home.timer, 0);
            break;
        default:
            break;
        }
        laser->next_command++;
    }
}

static void M_Accelerate(LASER *const laser, const float speed)
{
    BULLET_ACCELERATE *const state = &laser->accelerate;
    if (state->timer.current >= state->frames) {
        laser->running &= ~(uint32_t)BULLET_FLAG_ACCELERATE;
    } else {
        laser->speed += state->speed * speed;
        const VEC3 step = Vec3_Scale(state->accel, speed);
        laser->velocity.x += step.x;
        laser->velocity.y += step.y;
        laser->velocity.z += step.z;
        if (fabsf(laser->velocity.x) > 0.0001f
            || fabsf(laser->velocity.y) > 0.0001f) {
            laser->angle = X87_Atan2(laser->velocity.y, laser->velocity.x);
        }
    }
    FrameTimer_Tick(&state->timer, speed);
}

static void M_Turn(LASER *const laser, const float speed)
{
    BULLET_TURN *const turn = &laser->turn;
    float magnitude;
    if (turn->timer.current >= turn->frames) {
        M_PlaySound(laser->spawn.command_sound);
        turn->count = (int32_t)((uint32_t)turn->count + 1u);
        if (turn->count >= turn->max) {
            laser->running &= ~(uint32_t)BULLET_FLAG_TURN;
        }
        laser->angle += turn->angle;
        magnitude = laser->speed = turn->speed;
        FrameTimer_Reset(&turn->timer);
    } else {
        magnitude = laser->speed
            - turn->timer.elapsed * laser->speed / (float)turn->frames;
    }
    const VEC3 velocity = M_Polar(laser->angle, magnitude);
    laser->velocity.x = velocity.x;
    laser->velocity.y = velocity.y;
    FrameTimer_Tick(&turn->timer, speed);
}

static void M_Bounce(LASER *const laser)
{
    VEC3 tip = Vec3_Add(laser->pos, M_Polar(laser->angle, laser->length));
    tip.z = 0.0f;
    if (!M_Outside(tip, 0, 0)) {
        return;
    }
    bool reflected = false;
    const uint32_t sides = laser->bounce.sides;
    for (int32_t side = 0; side < 4; side++) {
        const uint32_t bit = 1u << side;
        if ((sides & bit) == 0) {
            continue;
        }
        LASER_SPAWN *const spawn = &laser->spawn;
        if ((side == 0 && tip.y < 0.0f) || (side == 1 && tip.y > 448.0)
            || (side == 2 && tip.x < -192.0f)
            || (side == 3 && tip.x > 192.0f)) {
            spawn->pos = tip;
            spawn->angle = -laser->angle;
            if (side == 0) {
                spawn->pos.y = -spawn->pos.y;
            } else if (side == 1) {
                spawn->pos.y = (float)(896.0 - spawn->pos.y);
            } else {
                spawn->pos.x = side == 2 //
                    ? (float)(-spawn->pos.x - 384.0)
                    : (float)(384.0 - spawn->pos.x);
                spawn->angle =
                    Angle_Normalize((float)(-laser->angle - (double)MATH_PI));
            }
            spawn->speed = laser->bounce.speed;
            reflected = true;
            LaserPool_Spawn(spawn);
        }
    }
    if (reflected) {
        laser->running &= ~(uint32_t)BULLET_FLAG_BOUNCE;
        M_PlaySound(laser->spawn.command_sound);
    }
}

static void M_LineCommands(LASER *const laser, const float speed)
{
    M_RunCommands(laser);
    if (laser->running == 0) {
        return;
    }
    if ((laser->running & BULLET_FLAG_ACCELERATE) != 0) {
        M_Accelerate(laser, speed);
    }
    if ((laser->running & BULLET_FLAG_TURN) != 0) {
        M_Turn(laser, speed);
    }
    if ((laser->running & BULLET_FLAG_BOUNCE) != 0) {
        M_Bounce(laser);
    }
    if ((laser->running & BULLET_FLAG_WAIT) != 0) {
        if (laser->wait_timer.current <= 0) {
            laser->running ^= BULLET_FLAG_WAIT;
        } else {
            FrameTimer_Advance(&laser->wait_timer, -1.0f, speed);
        }
    }
    if (laser->countdown != 0) {
        laser->countdown = (int32_t)((uint32_t)laser->countdown - 1u);
    }
}

static void M_ScaleSprites(LASER *const laser)
{
    ANM_VM *const vm = &laser->sprite;
    vm->scale_x = (float)((double)laser->width / vm->sprite_data->width);
    vm->scale_y = (float)((double)laser->length / vm->sprite_data->height);
    vm->scale_changed = true;
    Anm_Step(vm);
    if (laser->traveled == 0.0f) {
        Anm_Step(&laser->flare);
    }
}

static bool M_UpdateLine(LASER *const laser, const float speed)
{
    M_LineCommands(laser, speed);
    if (laser->length < laser->spawn.max_length) {
        laser->length += laser->speed * speed;
        if (laser->spawn.max_length < laser->length) {
            laser->length = laser->spawn.max_length;
        }
    } else {
        laser->traveled += laser->speed * speed;
        const VEC3 step = Vec3_Scale(laser->velocity, speed);
        laser->pos.x += step.x;
        laser->pos.y = step.y + laser->pos.y;
        laser->pos.z = step.z + laser->pos.z;
        if (laser->spawn.distance > 0.0f
            && laser->length + laser->traveled > laser->spawn.distance) {
            laser->length = laser->spawn.distance - laser->traveled;
            laser->spawn.max_length = laser->length;
            if (laser->length <= 0.0f) {
                return true;
            }
        }
    }
    if (laser->start_timer.current <= 0) {
        const VEC3 tip =
            Vec3_Add(M_Polar(laser->angle, laser->length), laser->pos);
        if (M_Outside(laser->pos, laser->width, laser->width)
            && M_Outside(tip, laser->width, laser->width)) {
            return true;
        }
    } else {
        FrameTimer_Advance(&laser->start_timer, -1.0f, speed);
    }
    if (laser->length > 16.0f && laser->width > 3.0f) {
        const VEC3 origin = Vec3_Add(
            laser->pos, M_Polar(laser->angle, (float)(laser->length / 10.0)));
        double width;
        if (laser->width < 32.0f) {
            width = laser->width * 0.5;
        } else {
            width = laser->width - (16.0 + laser->width) * 0.5;
        }
        const int32_t result = M_CheckPlayer(
            origin, laser->angle, width, (float)(laser->length * 4.0 / 5.0));
        if (result == 1) {
            Laser_CutRect(
                laser, *m_Input->player_pos, (VEC3) { 32, 32, 0 }, false, true);
        } else if (result == 2) {
            if (laser->graze_timer.current % M_GRAZE_INTERVAL == 0) {
                M_Graze(laser);
            }
            FrameTimer_Tick(&laser->graze_timer, speed);
        }
    }
    M_ScaleSprites(laser);
    return false;
}

static bool M_UpdateBeam(LASER *const laser, const float speed)
{
    if (laser->length < laser->spawn.max_length) {
        laser->length += laser->speed * speed;
        if (laser->spawn.max_length < laser->length) {
            laser->length = laser->spawn.max_length;
        }
    }
    laser->angle =
        Angle_AddNormalizeWide(laser->angle, laser->spawn.turn_speed * speed);
    if ((laser->spawn.flags & LASER_BEAM_FOLLOW_BOSS) != 0
        && m_Input->boss_pos != nullptr) {
        laser->pos = *m_Input->boss_pos;
    }
    const VEC3 step = Vec3_Scale(laser->spawn.velocity, speed);
    laser->pos.x += step.x;
    laser->pos.y += step.y;
    laser->pos.z = step.z + laser->pos.z;
    switch (laser->state) {
    case LASER_WAITING:
        if (laser->timer.current >= laser->spawn.wait_frames) {
            FrameTimer_Set(&laser->timer, 0);
            laser->state = LASER_GROWING;
        }
        break;
    case LASER_GROWING:
        if (laser->timer.current < laser->spawn.grow_frames) {
            laser->width = laser->spawn.width * laser->timer.elapsed
                / laser->spawn.grow_frames;
            break;
        }
        FrameTimer_Set(&laser->timer, 0);
        laser->width = laser->spawn.width;
        laser->state = LASER_ON;
        [[fallthrough]];
    case LASER_ON:
        if (laser->timer.current < laser->spawn.hold_frames) {
            break;
        }
        FrameTimer_Set(&laser->timer, 0);
        laser->state = LASER_SHRINKING;
        [[fallthrough]];
    case LASER_SHRINKING:
        if (laser->timer.current >= laser->spawn.shrink_frames) {
            return true;
        }
        laser->width = laser->spawn.width
            - laser->timer.elapsed * laser->spawn.width
                / laser->spawn.shrink_frames;
        break;
    default:
        break;
    }
    if ((laser->state == LASER_GROWING || laser->state == LASER_ON)
        && laser->length > 16.0f) {
        const VEC3 origin = Vec3_Add(
            laser->pos, M_Polar(laser->angle, (float)(laser->length / 10.0)));
        double width;
        if (laser->width < 32.0f) {
            width = laser->width * 0.5;
        } else {
            width = laser->width - (16.0 + laser->width) / 3.0;
        }
        const int32_t result = M_CheckPlayer(
            origin, laser->angle, width, (float)(laser->length * 4.0 / 5.0));
        if (result == 1) {
            Laser_CutRect(
                laser, *m_Input->player_pos, (VEC3) { 32, 32, 0 }, false, true);
        } else if (
            result == 2 && laser->timer.current % M_GRAZE_INTERVAL == 0) {
            M_Graze(laser);
        }
    }
    M_ScaleSprites(laser);
    return false;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (m_Input->blocks_updates || m_Input->hides_lasers) {
        return CHAIN_CONTINUE;
    }
    const float saved = GameTime_GetSpeed();
    if (m_Input->freezes_time) {
        GameTime_SlowDown(0);
    }
    const float speed = GameTime_GetSpeed();
    LASER *next;
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = next) {
        next = laser->next;
        if (laser->cancelled != 0) {
            laser->cancelled++;
            if (laser->cancelled >= 2) {
                M_Unlink(laser);
                continue;
            }
        }
        bool ended = laser->state == LASER_REMOVED;
        if (!ended) {
            if (laser->kind == LASER_LINE) {
                ended = M_UpdateLine(laser, speed);
            } else {
                ended = M_UpdateBeam(laser, speed);
            }
        }
        if (ended) {
            M_Unlink(laser);
        } else {
            FrameTimer_Tick(&laser->timer, speed);
            laser->started = true;
        }
    }
    GameTime_SlowDown(saved);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (m_Input->hides_lasers) {
        return CHAIN_CONTINUE;
    }
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state == LASER_REMOVED) {
            continue;
        }
        laser->sprite.pos = Playfield_ToScreen(laser->pos);
        laser->sprite.rotation.z =
            Angle_AddNormalizeWide(laser->angle, MATH_HALF_PI);
        laser->sprite.rotation_changed = true;
        Anm_DrawSprite(&laser->sprite, Render_GetDraw());
        if (laser->traveled == 0.0f) {
            laser->flare.pos = Playfield_ToScreen(laser->pos);
            Anm_DrawSprite(&laser->flare, Render_GetDraw());
        }
    }
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    Chain_Remove(&m_DrawElem);
    LaserPool_Reset();
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Input = nullptr;
}

static bool M_Protected(const LASER *const laser, const bool respect)
{
    if (!respect) {
        return false;
    }
    if (laser->kind == LASER_LINE) {
        return laser->countdown != 0;
    }
    return (laser->spawn.flags & LASER_BEAM_PROTECTED) != 0;
}

static bool M_HasSample(const LASER *const laser, const float done)
{
    return laser->kind == LASER_LINE //
        ? done + 8.0 <= laser->length
        : done + 8.0 < laser->length;
}

static bool M_Covers(
    const M_CUT *const cut, const LASER *const laser, const VEC3 point)
{
    if (!cut->circle) {
        return !(
            point.x < cut->low.x || point.x > cut->high.x
            || point.y < cut->low.y || point.y > cut->high.y);
    }
    const float x = cut->center.x - point.x;
    const float y = cut->center.y - point.y;
    const float squared =
        laser->kind == LASER_LINE ? y * y + x * x : x * x + y * y;
    return !(squared > cut->radius_squared);
}

static void M_CutEffect(
    const LASER *const laser, const M_CUT *const cut, const VEC3 point,
    const uint32_t effects)
{
    const bool inside = cut->circle //
        ? !M_OutsideWide(point, 32.0)
        : !M_Outside(point, 32.0f, 32.0f);
    if ((effects & LASER_CLEAR_ITEMS) != 0 && inside) {
        const float x = cut->center.x - point.x;
        const float y = cut->center.y - point.y;
        if (!cut->circle || laser->kind == LASER_LINE
            || x * x + y * y <= cut->radius_squared) {
            M_Item(point);
        }
    }
    if ((effects & LASER_CLEAR_RETALIATION) != 0 && inside) {
        const float angle =
            Angle_Normalize((float)(laser->angle + (double)MATH_PI));
        Player_FireRetaliationShot(m_Input->shots, point, angle);
    }
    if (laser->kind == LASER_LINE || inside) {
        M_Effect(laser->spawn.color * 2 + 2, point);
    }
}

static void M_KeepLine(
    LASER *const laser, const VEC3 origin, const VEC3 step,
    const bool *const removed, const int32_t samples, const int32_t hits)
{
    if (hits >= samples) {
        laser->cancelled = 1;
        return;
    }
    int32_t cursor = 0;
    while (cursor < samples && removed[cursor]) {
        cursor++;
    }
    if (cursor != 0) {
        laser->pos = Vec3_Add(laser->pos, Vec3_Scale(step, (float)cursor));
        laser->length -= (float)cursor * 16.0f;
        if (laser->length <= M_MIN_PIECE) {
            laser->cancelled = 1;
            return;
        }
        laser->spawn.max_length = laser->length;
        laser->traveled = (float)cursor * 16.0f;
    }
    int32_t retained = 0;
    while (cursor < samples && !removed[cursor]) {
        cursor++;
        retained++;
    }
    if (cursor >= samples) {
        return;
    }
    laser->spawn.max_length -= laser->length - retained * 16.0f;
    laser->length = (float)(retained * 16.0);
    if (laser->length < M_MIN_PIECE) {
        laser->cancelled = 1;
    }
    while (cursor < samples) {
        while (cursor < samples && removed[cursor]) {
            cursor++;
        }
        if (cursor >= samples) {
            break;
        }
        const int32_t first = cursor;
        int32_t run = 0;
        while (cursor < samples && !removed[cursor]) {
            cursor++;
            run++;
        }
        LASER_SPAWN spawn = laser->spawn;
        spawn.length = spawn.max_length = (float)(run * 16.0);
        if (spawn.max_length > M_MIN_PIECE) {
            spawn.pos = Vec3_Add(origin, Vec3_Scale(step, (float)first));
            LaserPool_Spawn(&spawn);
        }
    }
}

static void M_KeepBeam(
    LASER *const laser, const M_CUT *const cut, const VEC3 origin,
    const VEC3 step, const bool *const removed, const int32_t samples)
{
    int32_t cursor = 0;
    while (cursor < samples && removed[cursor]) {
        cursor++;
    }
    if (cursor != 0) {
        laser->length = 0.0f;
    } else {
        int32_t retained = 0;
        while (cursor < samples && !removed[cursor]) {
            cursor++;
            retained++;
        }
        if (cursor < samples) {
            laser->length = (float)(retained * 16.0);
        }
    }
    while (cursor < samples) {
        while (cursor < samples && removed[cursor]) {
            cursor++;
        }
        if (cursor >= samples) {
            break;
        }
        const int32_t first = cursor;
        int32_t run = 0;
        while (cursor < samples && !removed[cursor]) {
            cursor++;
            run++;
        }
        const VEC3 start = Vec3_Add(origin, Vec3_Scale(step, (float)first));
        if (cut->circle && M_OutsideWide(start, 32.0)) {
            continue;
        }
        LASER_SPAWN spawn = {};
        spawn.kind = LASER_LINE;
        spawn.pos = start;
        spawn.length = spawn.max_length = (float)(run * 16.0);
        spawn.type = laser->spawn.type;
        spawn.color = laser->spawn.color;
        spawn.speed = 8.0f;
        spawn.angle = laser->angle;
        spawn.width = laser->width;
        spawn.distance = laser->spawn.max_length - (float)first * 16.0f;
        LaserPool_Spawn(&spawn);
    }
}

static int32_t M_Cut(
    LASER *const laser, const M_CUT *const cut, const uint32_t effects,
    const bool respect)
{
    if (M_Protected(laser, respect)) {
        return 0;
    }
    const bool line = laser->kind == LASER_LINE;
    if (!(line ? laser->length >= 16.0 : laser->length > 16.0)) {
        return 0;
    }
    const VEC3 origin = laser->pos;
    VEC3 step = M_Polar(laser->angle, 8.0f);
    VEC3 point = Vec3_Add(origin, step);
    point.z = 0;
    step = Vec3_Add(step, step);
    size_t capacity = 256;
    bool *removed = Mem_AllocArrZ(capacity, sizeof(bool));
    int32_t samples = 0;
    int32_t hits = 0;
    float done = 8.0f;
    do {
        if ((size_t)samples == capacity) {
            const size_t previous = capacity;
            capacity *= 2;
            removed = Mem_ReallocArr(removed, capacity, sizeof(bool));
            memset(removed + previous, 0, (capacity - previous) * sizeof(bool));
        }
        if (M_Covers(cut, laser, point)) {
            hits++;
            removed[samples] = true;
            M_CutEffect(laser, cut, point, effects);
        }
        samples++;
        point = Vec3_Add(point, step);
        done = (float)(done + 16.0);
    } while (M_HasSample(laser, done));
    if (hits != 0) {
        if (line) {
            M_KeepLine(laser, origin, step, removed, samples, hits);
        } else {
            M_KeepBeam(laser, cut, origin, step, removed, samples);
        }
    }
    Mem_Free(removed);
    return hits;
}

RESULT LaserPool_Register(const LASER_INPUT *const input)
{
    LaserPool_Remove();
    FAIL_IF(
        input == nullptr || input->shots == nullptr
            || input->shots->movement == nullptr || input->player_pos == nullptr
            || input->player_half_size == nullptr
            || input->player_mode == nullptr || input->player_flags == nullptr
            || input->invulnerable_frames == nullptr
            || input->begin_collision == nullptr,
        "laser player owners are missing");
    MUST(Anm_LoadCached(BULLET_ANM_SLOT, "bullet.anm"));
    const ANM_FILE *const file = Anm_GetFile(BULLET_ANM_SLOT);
    for (int32_t type = 0; type < BULLET_TYPE_COUNT; type++) {
        const int32_t script = g_BulletTypes[type].script;
        FAIL_IF(
            script >= file->script_count || file->scripts[script].count == 0,
            "laser bullet script %d is missing", script);
    }
    for (int32_t color = 0; color < 16; color++) {
        const int32_t script = color + 47;
        FAIL_IF(
            script >= file->script_count || file->scripts[script].count == 0,
            "laser flare script %d is missing", script);
    }
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Pool.last_id = M_FIRST_ID;
    m_Input = input;
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Deleted;
    m_CalcElem.disabled = true;
    RESULT result = Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
    if (!IS_OK(result)) {
        LaserPool_Remove();
        return result;
    }
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_DrawElem.disabled = true;
    result = Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
    if (!IS_OK(result)) {
        LaserPool_Remove();
    }
    return result;
}

void LaserPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void LaserPool_SetEnabled(const bool enabled)
{
    m_CalcElem.disabled = !enabled;
    m_DrawElem.disabled = !enabled;
}

void LaserPool_Reset(void)
{
    LASER *next;
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = next) {
        next = laser->next;
        M_Unlink(laser);
    }
}

int32_t LaserPool_Spawn(const LASER_SPAWN *const spawn)
{
    if (m_Pool.count >= LASER_COUNT) {
        return 0;
    }
    m_Pool.last_id = (int32_t)((uint32_t)m_Pool.last_id + 1u);
    if (m_Pool.last_id < M_FIRST_ID) {
        m_Pool.last_id = M_FIRST_ID;
    }
    if (spawn->kind != LASER_LINE && spawn->kind != LASER_BEAM) {
        return m_Pool.last_id;
    }
    LASER *const laser = Mem_AllocZ(sizeof(*laser));
    laser->id = m_Pool.last_id;
    laser->kind = spawn->kind;
    laser->spawn = *spawn;
    laser->state = spawn->kind == LASER_LINE ? LASER_ON : LASER_WAITING;
    laser->type = spawn->type;
    laser->color = spawn->color;
    FrameTimer_Reset(&laser->timer);
    laser->prev = m_Pool.last;
    if (m_Pool.last != nullptr) {
        m_Pool.last->next = laser;
    } else {
        m_Pool.first = laser;
    }
    m_Pool.last = laser;
    m_Pool.count++;
    M_StartSprites(laser);
    if (spawn->kind == LASER_LINE) {
        FrameTimer_Set(&laser->start_timer, 30);
        FrameTimer_Reset(&laser->graze_timer);
        laser->traveled = spawn->length > 0.0f ? 0.01f : 0.0f;
        laser->width = spawn->width;
        laser->velocity = M_Polar(spawn->angle, spawn->speed);
    } else {
        laser->width = 2.0f;
        if ((spawn->flags & LASER_BEAM_SET_ID) != 0) {
            laser->id = spawn->id;
        }
    }
    laser->pos = spawn->pos;
    laser->length = spawn->length;
    laser->speed = spawn->speed;
    laser->angle = spawn->angle;
    if (spawn->sound >= 0) {
        Sound_PlayEffectAt(spawn->sound, 0.0f);
    }
    return m_Pool.last_id;
}

LASER *LaserPool_Find(const int32_t id)
{
    if (id != 0) {
        for (LASER *laser = m_Pool.first; laser != nullptr;
             laser = laser->next) {
            if (laser->id == id) {
                return laser;
            }
        }
    }
    return nullptr;
}

void Laser_SetPosition(LASER *const laser, const VEC3 pos)
{
    laser->pos = pos;
}

void Laser_SetSpeed(LASER *const laser, const float speed)
{
    laser->speed = speed;
}

void Laser_SetWidth(LASER *const laser, const float width)
{
    laser->width = width;
}

void Laser_SetAngle(LASER *const laser, const float angle)
{
    laser->angle = angle;
}

void Laser_SetTurnSpeed(LASER *const laser, const float speed)
{
    if (laser->kind == LASER_BEAM) {
        laser->spawn.turn_speed = speed;
    } else {
        laser->spawn.width = speed;
    }
}

void Laser_SetId(LASER *const laser, const int32_t id)
{
    laser->id = id;
}

void Laser_SetSourceMotion(LASER *const laser, const VEC3 value)
{
    if (laser->kind == LASER_BEAM) {
        laser->spawn.velocity = value;
    } else {
        laser->spawn.angle = value.x;
        laser->spawn.max_length = value.y;
        laser->spawn.length = value.z;
    }
}

void LaserPool_FreeAll(void)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->state != LASER_REMOVED && laser->cancelled == 0) {
            laser->cancelled = 1;
        }
    }
}

int32_t Laser_Cancel(
    LASER *const laser, const bool items, const bool respect_protection)
{
    if (M_Protected(laser, respect_protection)) {
        return 0;
    }
    int32_t count = 0;
    VEC3 step = M_Polar(laser->angle, 8.0f);
    VEC3 point = Vec3_Add(laser->pos, step);
    step = Vec3_Add(step, step);
    float done = 8.0f;
    if (16.0 < laser->length) {
        do {
            count++;
            if (laser->kind == LASER_LINE || !M_OutsideWide(point, 16.0)) {
                M_Effect(laser->spawn.color * 2 + 2, point);
                if (items && !M_OutsideWide(point, 32.0)) {
                    M_Item(point);
                }
            }
            point = Vec3_Add(point, step);
            done = (float)(done + 16.0);
        } while (done + 8.0 < laser->length);
    }
    laser->state = LASER_REMOVED;
    return count;
}

int32_t LaserPool_Cancel(const int32_t id)
{
    LASER *const laser = LaserPool_Find(id);
    return laser != nullptr ? Laser_Cancel(laser, false, false) : 0;
}

int32_t LaserPool_CancelToItems(const int32_t id)
{
    LASER *const laser = LaserPool_Find(id);
    return laser != nullptr ? Laser_Cancel(laser, true, false) : 0;
}

void LaserPool_CancelAll(void)
{
    LaserPool_ClearAll(false, false);
}

void LaserPool_CancelAllToItems(void)
{
    LaserPool_ClearAll(true, false);
}

void LaserPool_ClearAll(const bool items, const bool respect_protection)
{
    LASER *next;
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = next) {
        next = laser->next;
        if (laser->state != LASER_REMOVED) {
            Laser_Cancel(laser, items, respect_protection);
        }
    }
}

int32_t Laser_CutRect(
    LASER *const laser, const VEC3 center, const VEC3 size, const bool items,
    const bool respect_protection)
{
    const VEC3 half = Vec3_Scale(size, 0.5f);
    const M_CUT cut = {
        .center = center,
        .low = Vec3_Sub(center, half),
        .high = Vec3_Add(center, half),
    };
    return M_Cut(
        laser, &cut, items ? LASER_CLEAR_ITEMS : 0, respect_protection);
}

int32_t Laser_CutCircle(
    LASER *const laser, const VEC3 center, const float radius,
    const uint32_t effects, const bool respect_protection)
{
    const M_CUT cut = {
        .circle = true,
        .center = center,
        .radius_squared = radius * radius,
    };
    return M_Cut(laser, &cut, effects, respect_protection);
}

int32_t LaserPool_CutRect(const VEC3 center, const VEC3 size)
{
    return LaserPool_ClearRect(center, size, false, false);
}

int32_t LaserPool_CutRectToItems(const VEC3 center, const VEC3 size)
{
    return LaserPool_ClearRect(center, size, true, false);
}

int32_t LaserPool_CutCircle(const VEC3 center, const float radius)
{
    return LaserPool_ClearCircle(center, radius, 0, false);
}

int32_t LaserPool_CutCircleToItems(const VEC3 center, const float radius)
{
    return LaserPool_ClearCircle(center, radius, LASER_CLEAR_ITEMS, false);
}

int32_t LaserPool_ClearRect(
    const VEC3 center, const VEC3 size, const bool items,
    const bool respect_protection)
{
    int32_t count = 0;
    LASER *next;
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = next) {
        next = laser->next;
        if (laser->state != LASER_REMOVED) {
            count +=
                Laser_CutRect(laser, center, size, items, respect_protection);
        }
    }
    return count;
}

int32_t LaserPool_ClearCircle(
    const VEC3 center, const float radius, const uint32_t effects,
    const bool respect_protection)
{
    int32_t count = 0;
    LASER *next;
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = next) {
        next = laser->next;
        if (laser->state != LASER_REMOVED) {
            count += Laser_CutCircle(
                laser, center, radius, effects, respect_protection);
        }
    }
    return count;
}

int32_t Laser_ProbeCircle(
    const LASER *const laser, const VEC3 pos, const float radius)
{
    const VEC3 center = M_RotatePoint(pos, laser->pos, laser->angle, true);
    const VEC3 extent = { radius, radius, radius };
    const bool separated = M_Separated(
        Vec3_Sub(center, extent), Vec3_Add(center, extent), laser->width,
        laser->length);
    return separated ? 0 : 2;
}

void LaserPool_AdjustWaitingAim(const float angle_step)
{
    for (LASER *laser = m_Pool.first; laser != nullptr; laser = laser->next) {
        if (laser->kind != LASER_BEAM || laser->state != LASER_WAITING) {
            continue;
        }
        const VEC3 origin = Vec3_Add(
            laser->pos, M_Polar(laser->angle, (float)(laser->length / 10.0)));
        laser->spawn.angle = Angle_Normalize(laser->spawn.angle - angle_step);
        if (M_PlayerOverlap(origin, laser->angle, 5.0f, laser->length) == 1
            || laser->timer.current
                >= (int32_t)((uint32_t)laser->spawn.wait_frames - 60u)) {
            laser->sprite.use_color2 = true;
            laser->sprite.color2 = COLOR_ARGB(255, 255, 64, 64);
        } else {
            laser->sprite.use_color2 = false;
            laser->warning = 0;
            const float difference =
                M_Difference(laser->spawn.angle, laser->angle);
            double advance;
            if (!(fabsf(difference) < (double)M_AIM_THRESHOLD)) {
                advance = difference * (double)0.1f;
            } else {
                advance = difference;
            }
            laser->angle = Angle_Normalize((float)(laser->angle + advance));
        }
    }
}
