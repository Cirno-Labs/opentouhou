#include "th11/bullet_pool.h"

#include "th11/angle.h"
#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/item_pool.h"
#include "th11/player/shots.h"
#include "th11/playfield.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define M_CALC_PRIORITY 20
#define M_DRAW_PRIORITY 29
#define M_FIRE_OUTSIDE_FRAMES 10
#define M_START_FAST_FRAMES 16
#define M_GRAZE_SCRIPT 156
#define M_REVERSED_SCRIPT 34
#define M_CLEAR_SCRIPT 93
#define M_EFFECT_LAYER 22
#define M_CLEAR_SMALL_WIDTH 16.0f
#define M_CLEAR_MEDIUM_WIDTH 32.0f
#define M_GRAZE_SOUND 28
#define M_CANCEL_ITEM_SPEED 0.6f
// Names the bullet type that a field bullet turns back into.
#define M_PLAIN_TYPE 1
// Names the bullet type of the bullets that the field conversions make.
#define M_FIELD_TYPE 28
// Names the sprite interrupt that a bullet's change of look sends.
#define M_RESTYLE_INTERRUPT 2
// Holds how much bigger than its type's a radial field bullet's hitbox is.
#define M_RADIAL_FIELD_SCALE 1.2f
// Holds how much bigger than its type's an angular field bullet's hitbox
// is.
#define M_ANGULAR_FIELD_SCALE 1.6f
// Holds how far inside the ripple's radius the radial conversion stops.
#define M_RADIAL_INSET 32.0
#define M_SPRITE_FLY 2
#define M_SPRITE_CANCEL 1
#define M_SPRITE_SPAWN_1 7
#define M_OWN_ANGLE -990.0f
#define M_PLAYER_ANGLE 990.0f
#define M_OWN_SPEED -999.0f
#define M_PLAY_LEFT (g_Playfield->area.x)
#define M_PLAY_TOP (g_Playfield->area.y)
#define M_PLAY_WIDTH (g_Playfield->area.width)
#define M_PLAY_HEIGHT (g_Playfield->area.height)
#define M_PLAY_RIGHT (M_PLAY_LEFT + M_PLAY_WIDTH)
#define M_PLAY_BOTTOM (M_PLAY_TOP + M_PLAY_HEIGHT)
#define M_LEAVE_TOP -64.0f
#define M_BEAM_LENGTH 295.0f
#define M_BEAM_HALF_WIDTH 8.0f
#define M_MOVE_RELATIVE 0x100
#define M_MOVE_EASE_MASK 0xff

static const int32_t m_CancelByColor[8] = {
    2, 6, 10, 14, 18, 22, 26, 32,
};

// Tints the clear effect of BulletPool_ClearRect by the bullet's color, for
// sprites up to M_CLEAR_SMALL_WIDTH wide.
static const uint32_t m_ClearTintsSmall[16] = {
    0xff808080, 0xffff1010, 0xffff1010, 0xff801080, 0xff801080, 0xff1010ff,
    0xff1010ff, 0xff108080, 0xff108080, 0xff10ff10, 0xff10ff10, 0xff10ff10,
    0xff808010, 0xff808010, 0xff808010, 0xff808080,
};

// Tints the clear effect for sprites up to M_CLEAR_MEDIUM_WIDTH wide.
static const uint32_t m_ClearTintsMedium[8] = {
    0xff808080, 0xffff1010, 0xff801080, 0xff1010ff,
    0xff108080, 0xff10ff10, 0xff808010, 0xff808080,
};

// Tints the clear effect for wider sprites.
static const uint32_t m_ClearTintsLarge[4] = {
    0xffff1010,
    0xff1010ff,
    0xff10ff10,
    0xff808010,
};

static const int32_t m_GrazeValues[5] = {
    800, 500, 500, 500, 500,
};

static BULLET_POOL m_Pool;
const BULLET_POOL *const g_BulletPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static const BULLET_INPUT *m_Input;

static void M_SetPolar(VEC3 *const out, const float angle, const float speed)
{
    X87_SinCosScale(angle, speed, &out->x, &out->y);
}

static float M_AngleTo(const VEC3 from, const VEC3 to)
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    if (dy == 0.0f && dx == 0.0f) {
        return MATH_PI / 2.0f;
    }
    return X87_Atan2(dy, dx);
}

static void M_DropItem(const VEC3 pos)
{
    ItemPool_Spawn(
        pos, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI, M_CANCEL_ITEM_SPEED);
}

static float M_AngleDifference(const float first, const float second)
{
    if (first - second > MATH_PI) {
        return (float)(first - (second + (double)MATH_TWO_PI));
    }
    if (second - first > MATH_PI) {
        return (float)(first - (second - (double)MATH_TWO_PI));
    }
    return first - second;
}

static void M_PlaySound(const int32_t sound)
{
    if (sound >= 0) {
        Sound_PlayEffect(sound);
    }
}

static ANM_ID M_SpawnEffect(const int32_t script, const VEC3 pos)
{
    return Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, script, M_EFFECT_LAYER,
        Playfield_ToScreen(pos));
}

static bool M_IsOutside(
    const VEC3 pos, const float width, const float height, const float top)
{
    const float half_width = width * 0.5f;
    if (half_width + pos.x <= M_PLAY_LEFT
        || pos.x - half_width >= M_PLAY_RIGHT) {
        return true;
    }
    const float half_height = height * 0.5f;
    return half_height + pos.y <= top || pos.y - half_height >= M_PLAY_BOTTOM;
}

static bool M_IsOutsideMargin(const VEC3 pos, const float margin)
{
    return pos.x + margin <= M_PLAY_LEFT || pos.x - margin >= M_PLAY_RIGHT
        || pos.y + margin <= M_PLAY_TOP || pos.y - margin >= M_PLAY_BOTTOM;
}

static float M_CommandAngle(const BULLET *const bullet, const float value)
{
    if (value <= M_OWN_ANGLE) {
        return bullet->angle;
    }
    if (value >= M_PLAYER_ANGLE) {
        return M_AngleTo(bullet->pos, *m_Input->player_pos);
    }
    return value;
}

static int32_t M_TransformSprite(ANM_VM *const vm, const int32_t sprite)
{
    const BULLET *const bullet =
        (const BULLET *)((const char *)vm - offsetof(BULLET, sprite));
    const BULLET_TYPE *const type = &g_BulletTypes[bullet->type];
    if (type->sprites[0] < 0) {
        return sprite;
    }
    return type->sprites[sprite + bullet->color * 3];
}

static void M_StartSprite(BULLET *const bullet, const int32_t script)
{
    Anm_InitVm(&bullet->sprite);
    bullet->sprite.transform_sprite = M_TransformSprite;
    Anm_ChangeScript(&bullet->sprite, BULLET_ANM_SLOT, script);
}

static int32_t M_CancelScript(const int16_t type, const int16_t color)
{
    switch (g_BulletTypes[type].cancel_kind) {
    case 0:
        return color * 2 + 2;
    case 1:
        return m_CancelByColor[color];
    case 3:
        return 14;
    case 4:
        return 4;
    default:
        return -1;
    }
}

// Gives bullet the look, hitbox and cancel script of type in color, with
// a square hitbox of size.
static void M_Restyle(
    BULLET *const bullet, const int16_t type, const int16_t color,
    const float size)
{
    bullet->type = type;
    bullet->color = color;
    bullet->hitbox_size = (VEC2) { size, size };
    M_StartSprite(bullet, g_BulletTypes[type].script);
    bullet->circle_hitbox = g_BulletTypes[type].cancel_kind == 2;
    bullet->cancel_script = M_CancelScript(type, color);
}

static void M_ChangeAppearance(
    BULLET *const bullet, const BULLET_COMMAND *const command,
    const bool signal)
{
    const int16_t type = (int16_t)command->frames;
    const float size = g_BulletTypes[type].hitbox_size;
    M_Restyle(bullet, type, (int16_t)command->count, size);
    if (signal) {
        bullet->sprite.pending_interrupt = M_RESTYLE_INTERRUPT;
    }
}

// A BULLET_FLAG_FIRE command takes two records. The first holds speed1
// and speed2 in args and the columns in count. Its frames packs the rest:
// bit 31 detaches, which cancels the bullet after firing and skips one more
// command. Bits 24 to 30 hold the aim and bits 16 to 23 the type. Bits 8
// to 15 hold the signed color and bits 0 to 7 the first command. The second
// record holds angle1 and angle2 in args, the rows in frames and the
// shooter flags in count.
#define M_FIRE_DETACH 0x80000000u
#define M_FIRE_AIM_SHIFT 24
#define M_FIRE_AIM_MASK 0x7fu
#define M_FIRE_TYPE_SHIFT 16
#define M_FIRE_TYPE_MASK 0xffu
#define M_FIRE_COLOR_SHIFT 8
#define M_FIRE_FIRST_COMMAND_MASK 0xffu

static void M_FireChild(BULLET *const bullet, const BULLET_COMMAND *command)
{
    BULLET_SHOOTER shooter = {};
    const uint32_t packed = (uint32_t)command->frames;
    shooter.pos = bullet->pos;
    shooter.aim = (BULLET_AIM)((packed >> M_FIRE_AIM_SHIFT) & M_FIRE_AIM_MASK);
    shooter.type = (int16_t)((packed >> M_FIRE_TYPE_SHIFT) & M_FIRE_TYPE_MASK);
    shooter.color = (int8_t)(packed >> M_FIRE_COLOR_SHIFT);
    shooter.speed1 = command->args[0];
    shooter.speed2 = command->args[1];
    shooter.first_command = packed & M_FIRE_FIRST_COMMAND_MASK;
    shooter.columns = (int16_t)command->count;
    const BULLET_COMMAND *const next = command + 1;
    shooter.rows = (int16_t)next->frames;
    shooter.flags = (uint32_t)next->count;
    shooter.angle1 = next->args[0];
    shooter.angle2 = next->args[1];
    shooter.bullet_sound = BULLET_NO_SOUND;
    memcpy(shooter.commands, bullet->commands, sizeof(shooter.commands));
    BulletPool_FirePattern(&shooter);
}

static bool M_IsCancellable(const BULLET *const bullet)
{
    return bullet->state == BULLET_FLYING || bullet->state == BULLET_SPAWNING;
}

static void M_RunCommands(BULLET *const bullet)
{
    while (bullet->next_command < BULLET_COMMAND_COUNT) {
        const int32_t index = bullet->next_command;
        const BULLET_COMMAND *const command = &bullet->commands[index];
        const uint32_t flag = command->flag;
        if (flag == 0) {
            return;
        }
        if (command->concurrent == 0 && bullet->running != 0) {
            return;
        }
        switch (flag) {
        case BULLET_FLAG_NOP:
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_START_FAST:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->start_fast.timer, 0);
            break;
        case BULLET_FLAG_ACCELERATE:
            bullet->running |= flag;
            bullet->accelerate.speed = command->args[0];
            bullet->accelerate.angle = M_CommandAngle(bullet, command->args[1]);
            FrameTimer_Set(&bullet->accelerate.timer, 0);
            bullet->accelerate.frames = command->frames;
            M_SetPolar(
                &bullet->accelerate.accel, bullet->accelerate.angle,
                bullet->accelerate.speed);
            if (index != 0) {
                M_PlaySound(bullet->sound);
            }
            break;
        case BULLET_FLAG_CURVE:
            bullet->running |= flag;
            bullet->curve.speed = command->args[0];
            bullet->curve.angle = command->args[1];
            FrameTimer_Set(&bullet->curve.timer, 0);
            bullet->curve.frames = command->frames;
            if (index != 0) {
                M_PlaySound(bullet->sound);
            }
            break;
        case BULLET_FLAG_TURN:
        case BULLET_FLAG_TURN_AT_PLAYER:
        case BULLET_FLAG_TURN_TO:
            bullet->running |= flag;
            bullet->turn.angle = M_CommandAngle(bullet, command->args[0]);
            bullet->turn.speed = command->args[1] > M_OWN_SPEED
                ? command->args[1]
                : bullet->speed;
            FrameTimer_Reset(&bullet->turn.timer);
            bullet->turn.frames = command->frames;
            bullet->turn.max = command->count;
            bullet->turn.count = 0;
            break;
        case BULLET_FLAG_BOUNCE:
            bullet->running |= flag;
            bullet->bounce.speed = command->args[0];
            bullet->bounce.max = command->frames;
            bullet->bounce.count = 0;
            bullet->bounce.sides = (uint32_t)command->count;
            break;
        case BULLET_FLAG_COUNTDOWN:
            bullet->countdown = command->frames;
            break;
        case BULLET_FLAG_STAY_OUTSIDE:
            bullet->keep_outside_frames = command->frames;
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_CHANGE_TYPE:
        case BULLET_FLAG_CHANGE_TYPE_FLY:
            M_ChangeAppearance(
                bullet, command, flag == BULLET_FLAG_CHANGE_TYPE_FLY);
            break;
        case BULLET_FLAG_WAIT:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wait.timer, command->frames);
            break;
        case BULLET_FLAG_CANCEL:
            Bullet_Clear(bullet);
            break;
        case BULLET_FLAG_PLAY_SOUND:
            Sound_PlayEffectAt(command->frames, bullet->pos.x);
            break;
        case BULLET_FLAG_WRAP_X:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wrap.x, command->frames);
            break;
        case BULLET_FLAG_WRAP_Y:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wrap.y, command->frames);
            break;
        case BULLET_FLAG_FIRE: {
            M_FireChild(bullet, command);
            bullet->next_command = index + 2;
            if (((uint32_t)command->frames & M_FIRE_DETACH) == 0) {
                continue;
            }
            Bullet_Clear(bullet);
            break;
        }
        case BULLET_FLAG_STORE:
            bullet->command_value = command->frames;
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_JUMP:
            bullet->next_command = command->frames;
            continue;
        case BULLET_FLAG_HOME:
            bullet->running |= flag;
            bullet->home.rate = command->args[0];
            bullet->home.angle = command->args[1];
            FrameTimer_Reset(&bullet->home.timer);
            bullet->home.frames = command->frames;
            break;
        case BULLET_FLAG_MOVE: {
            bullet->running |= flag;
            VEC3 goal = {
                command->args[0],
                command->args[1],
                0.0f,
            };
            // The low byte of count holds the ANM_EASE, and M_MOVE_RELATIVE
            // makes the goal relative to the bullet.
            if ((command->count & M_MOVE_RELATIVE) != 0) {
                goal = Vec3_Add(goal, bullet->pos);
            }
            goal.z = 0.0f;
            bullet->move.goal = goal;
            bullet->move.speed = bullet->speed;
            bullet->move.frames = command->frames;
            FrameTimer_Set(&bullet->move.timer, 0);
            Anm_StartInterp(
                &bullet->move.interp, command->frames,
                (ANM_EASE)(command->count & M_MOVE_EASE_MASK), &bullet->pos.x,
                &goal.x, 3);
            break;
        }
        case BULLET_FLAG_SET_VELOCITY:
            // An angle of 990 or more aims at the player, turned by the angle
            // less 999. An angle or a speed below -990 keeps the bullet's.
            if (command->args[0] >= 990.0) {
                bullet->angle = Angle_AddNormalizeWide(
                    M_AngleTo(bullet->pos, *m_Input->player_pos),
                    (float)(command->args[0] - 999.0));
            } else if (command->args[0] >= -990.0) {
                bullet->angle = command->args[0];
            }
            if (command->args[1] >= -990.0) {
                bullet->speed = command->args[1];
            }
            M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
            break;
        case BULLET_FLAG_DRIFT:
            bullet->running |= flag;
            M_SetPolar(
                &bullet->drift.velocity, command->args[0], command->args[1]);
            bullet->drift.velocity.z = 0.0f;
            bullet->drift.frames = command->frames;
            FrameTimer_Reset(&bullet->drift.timer);
            break;
        case BULLET_FLAG_BLEND:
            bullet->sprite.blend_mode =
                command->frames != 0 ? ANM_BLEND_ADD : ANM_BLEND_ALPHA;
            break;
        default:
            break;
        }
        bullet->next_command++;
    }
}

static void M_StepStartFast(BULLET *const bullet, const float speed)
{
    FRAME_TIMER *const timer = &bullet->start_fast.timer;
    if (timer->current <= M_START_FAST_FRAMES) {
        float fast = (float)(5.0 - timer->elapsed * 5.0 * 0.0625);
        fast += bullet->speed;
        M_SetPolar(&bullet->velocity, bullet->angle, fast);
    } else {
        bullet->running ^= BULLET_FLAG_START_FAST;
    }
    FrameTimer_Tick(timer, speed);
}

static void M_StepAccelerate(BULLET *const bullet, const float speed)
{
    if (bullet->accelerate.timer.current >= bullet->accelerate.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_ACCELERATE;
    } else {
        bullet->speed += speed * bullet->accelerate.speed;
        bullet->velocity = Vec3_Add(
            bullet->velocity, Vec3_Scale(bullet->accelerate.accel, speed));
        if (fabsf(bullet->velocity.x) > 0.0001f
            || fabsf(bullet->velocity.y) > 0.0001f) {
            bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
        }
    }
    FrameTimer_Tick(&bullet->accelerate.timer, speed);
}

static void M_StepCurve(BULLET *const bullet, const float speed)
{
    if (bullet->curve.timer.current >= bullet->curve.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_CURVE;
    } else {
        bullet->angle =
            Angle_AddNormalizeWide(bullet->angle, speed * bullet->curve.angle);
        bullet->speed = speed * bullet->curve.speed + bullet->speed;
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    }
    FrameTimer_Tick(&bullet->curve.timer, speed);
}

static void M_StepTurn(BULLET *const bullet, const uint32_t flag, float speed)
{
    FRAME_TIMER *const timer = &bullet->turn.timer;
    float magnitude;
    if (timer->current >= bullet->turn.frames) {
        M_PlaySound(bullet->sound);
        if ((bullet->turn.count = (int32_t)((uint32_t)bullet->turn.count + 1u))
            >= bullet->turn.max) {
            bullet->running &= ~flag;
        }
        if (flag == BULLET_FLAG_TURN) {
            bullet->angle = bullet->turn.angle + bullet->angle;
        } else if (flag == BULLET_FLAG_TURN_TO) {
            bullet->angle = bullet->turn.angle;
        } else {
            const float aim = M_AngleTo(bullet->pos, *m_Input->player_pos);
            bullet->angle = Angle_AddNormalizeWide(aim, bullet->turn.angle);
        }
        bullet->speed = bullet->turn.speed;
        magnitude = bullet->speed;
        FrameTimer_Reset(timer);
    } else {
        magnitude = bullet->speed
            - timer->elapsed * bullet->speed / (float)bullet->turn.frames;
    }
    M_SetPolar(&bullet->velocity, bullet->angle, magnitude);
    FrameTimer_Tick(timer, speed);
}

static void M_StepBounce(BULLET *const bullet)
{
    VEC3 *const pos = &bullet->pos;
    if (!M_IsOutsideMargin(*pos, 0.0f)) {
        return;
    }
    bool bounced = false;
    const uint32_t sides = bullet->bounce.sides;
    if ((sides & BULLET_SIDE_TOP) != 0 && pos->y < 0.0f) {
        bullet->angle = -bullet->angle;
        pos->y = -pos->y;
        bounced = true;
    }
    if ((sides & BULLET_SIDE_BOTTOM) != 0 && pos->y >= 448.0f) {
        bullet->angle = -bullet->angle;
        pos->y = (float)((448.0 - pos->y) + 448.0);
        bounced = true;
    }
    if ((sides & BULLET_SIDE_RIGHT) != 0 && pos->x >= 192.0f) {
        bullet->angle = Angle_AddNormalizeWide(
            (float)(-bullet->angle - (double)MATH_PI), 0.0f);
        pos->x = (float)(384.0 - pos->x);
        bounced = true;
    }
    if ((sides & BULLET_SIDE_LEFT) != 0 && pos->x < -192.0f) {
        bullet->angle = Angle_AddNormalizeWide(
            (float)(-bullet->angle - (double)MATH_PI), 0.0f);
        pos->x = (float)(-384.0 - pos->x);
        bounced = true;
    }
    if (bullet->bounce.speed > -990.0) {
        bullet->speed = bullet->bounce.speed;
    }
    M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    if (bounced) {
        bullet->bounce.count = (int32_t)((uint32_t)bullet->bounce.count + 1u);
        M_PlaySound(bullet->sound);
    }
    if (bullet->bounce.count >= bullet->bounce.max) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_BOUNCE;
    }
}

static void M_StepHome(BULLET *const bullet, const float speed)
{
    if (bullet->home.timer.current >= bullet->home.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_HOME;
    } else {
        const float aim = M_AngleTo(bullet->pos, *m_Input->player_pos);
        const float target = Angle_AddNormalizeWide(bullet->home.angle, aim);
        const float turn = M_AngleDifference(target, bullet->angle)
            * bullet->home.rate * speed;
        bullet->angle = Angle_AddNormalizeWide(bullet->angle, turn);
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    }
    FrameTimer_Tick(&bullet->home.timer, speed);
}

static void M_StepWrap(
    BULLET *const bullet, const VEC2 size, const bool y, const float speed)
{
    if (!M_IsOutside(bullet->pos, size.x, size.y, M_PLAY_TOP)) {
        return;
    }
    float *const coord = y ? &bullet->pos.y : &bullet->pos.x;
    const float low = y ? M_PLAY_TOP : M_PLAY_LEFT;
    const float high = y ? M_PLAY_BOTTOM : M_PLAY_RIGHT;
    const float span =
        (y ? size.y : size.x) + (y ? M_PLAY_HEIGHT : M_PLAY_WIDTH);
    FRAME_TIMER *const timer = y ? &bullet->wrap.y : &bullet->wrap.x;
    if (*coord < low) {
        *coord = span + *coord;
    } else if (*coord > high) {
        *coord = *coord - span;
    } else {
        goto check;
    }
    FrameTimer_Advance(timer, -1.0f, speed);
    M_PlaySound(bullet->sound);
check:
    if (timer->current <= 0) {
        bullet->running ^= y ? BULLET_FLAG_WRAP_Y : BULLET_FLAG_WRAP_X;
    }
}

static void M_StepMove(BULLET *const bullet, const float speed)
{
    if (bullet->move.timer.current >= bullet->move.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_MOVE;
        bullet->speed = bullet->move.speed;
        bullet->pos = bullet->move.goal;
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    } else {
        VEC3 next;
        Anm_StepInterp(&bullet->move.interp, 3, &next.x, speed);
        bullet->velocity = Vec3_Sub(next, bullet->pos);
        if (fabsf(bullet->velocity.x) > 0.0001f
            || fabsf(bullet->velocity.y) > 0.0001f) {
            bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
        }
    }
    bullet->velocity.z = 0.0f;
    FrameTimer_Tick(&bullet->move.timer, speed);
}

static void M_StepDrift(BULLET *const bullet, const float speed)
{
    if (bullet->drift.timer.current >= bullet->drift.frames) {
        // Expiry ends SPAWN and CURVE, but DRIFT keeps running.
        bullet->running &= ~(uint32_t)(BULLET_FLAG_SPAWN | BULLET_FLAG_CURVE);
    } else {
        bullet->pos =
            Vec3_Add(bullet->pos, Vec3_Scale(bullet->drift.velocity, speed));
    }
    FrameTimer_Reset(&bullet->drift.timer);
}

static void M_StepRunning(BULLET *const bullet, const float speed)
{
    const uint32_t running = bullet->running;
    if ((running & BULLET_FLAG_START_FAST) != 0) {
        M_StepStartFast(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_ACCELERATE) != 0) {
        M_StepAccelerate(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_CURVE) != 0) {
        M_StepCurve(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_TURN) != 0) {
        M_StepTurn(bullet, BULLET_FLAG_TURN, speed);
    }
    if ((bullet->running & BULLET_FLAG_TURN_TO) != 0) {
        M_StepTurn(bullet, BULLET_FLAG_TURN_TO, speed);
    }
    if ((bullet->running & BULLET_FLAG_TURN_AT_PLAYER) != 0) {
        M_StepTurn(bullet, BULLET_FLAG_TURN_AT_PLAYER, speed);
    }
    if ((bullet->running & BULLET_FLAG_BOUNCE) != 0) {
        M_StepBounce(bullet);
    }
    if ((bullet->running & BULLET_FLAG_HOME) != 0) {
        M_StepHome(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_MOVE) != 0) {
        M_StepMove(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_DRIFT) != 0) {
        M_StepDrift(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_WAIT) != 0) {
        if (bullet->wait.timer.current <= 0) {
            bullet->running ^= BULLET_FLAG_WAIT;
        } else {
            FrameTimer_Advance(&bullet->wait.timer, -1.0f, speed);
        }
    }
}

static void M_TestPlayer(BULLET *const bullet)
{
    const int32_t contact = bullet->circle_hitbox
        ? m_Input->check_circle(bullet->pos, bullet->hitbox_size.x)
        : m_Input->check_rectangle(bullet->pos, bullet->hitbox_size);
    if (contact == 1) {
        bullet->state = BULLET_CANCELLED;
        bullet->sprite.pending_interrupt = M_SPRITE_CANCEL;
        if (bullet->cancel_script >= 0) {
            M_SpawnEffect(bullet->cancel_script, bullet->pos);
        }
    } else if (contact == 2 && !bullet->grazed) {
        Session_AddGraze();
        bullet->grazed = true;
        M_SpawnEffect(M_GRAZE_SCRIPT, bullet->pos);
        ASSERT(g_Session->run.difficulty >= 0 && g_Session->run.difficulty < 5);
        Session_AddGauge(m_GrazeValues[g_Session->run.difficulty]);
        Sound_PlayEffectAt(M_GRAZE_SOUND, bullet->pos.x);
    }
}

static bool M_Tick(BULLET *const bullet)
{
    if (bullet->removed) {
        return false;
    }
    const float speed = GameTime_GetSpeed();
    switch (bullet->state) {
    case BULLET_CANCELLED:
        bullet->pos = Vec3_Add(
            bullet->pos, Vec3_Scale(Vec3_Scale(bullet->velocity, speed), 0.5f));
        break;
    case BULLET_SPAWNING:
        bullet->pos = Vec3_Add(
            bullet->pos, Vec3_Scale(Vec3_Scale(bullet->velocity, speed), 0.5f));
        if (bullet->sprite.int_vars[0] == 0) {
            break;
        }
        bullet->state = BULLET_FLYING;
        [[fallthrough]];
    case BULLET_FLYING:
        M_RunCommands(bullet);
        if (bullet->running != 0) {
            M_StepRunning(bullet, speed);
        }
        bullet->pos =
            Vec3_Add(bullet->pos, Vec3_Scale(bullet->velocity, speed));
        if (bullet->harmful) {
            M_TestPlayer(bullet);
        }
        break;
    default:
        break;
    }
    const ANM_SPRITE *const sprite = bullet->sprite.sprite_data;
    if (sprite != nullptr) {
        const VEC2 size = { sprite->width, sprite->height };
        if ((bullet->running & BULLET_FLAG_WRAP_X) != 0) {
            M_StepWrap(bullet, size, false, speed);
        }
        if ((bullet->running & BULLET_FLAG_WRAP_Y) != 0) {
            M_StepWrap(bullet, size, true, speed);
        }
        if (bullet->keep_outside_frames <= 0
            && M_IsOutside(bullet->pos, size.x, size.y, M_LEAVE_TOP)) {
            return false;
        }
    }
    if (bullet->countdown != 0) {
        bullet->countdown = (int32_t)((uint32_t)bullet->countdown - 1u);
    }
    if (bullet->keep_outside_frames > 0) {
        bullet->keep_outside_frames--;
    }
    return !Anm_Step(&bullet->sprite);
}

static void M_ResetBullet(BULLET *const bullet)
{
    bullet->state = BULLET_FREE;
    FrameTimer_Reset(&bullet->timer);
    FrameTimer_Reset(&bullet->auxiliary_timer);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (m_Input->blocks_updates || m_Input->hides_bullets) {
        return CHAIN_CONTINUE;
    }
    BULLET *tails[BULLET_LAYER_COUNT] = {};
    memset(m_Pool.layers, 0, sizeof(m_Pool.layers));
    m_Pool.count = 0;
    const float speed = GameTime_GetSpeed();
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (!m_Input->freezes_bullets && !M_Tick(bullet)) {
            M_ResetBullet(bullet);
            continue;
        }
        const int32_t layer = bullet->layer;
        if (tails[layer] != nullptr) {
            tails[layer]->next_drawn = bullet;
        } else {
            m_Pool.layers[layer] = bullet;
        }
        tails[layer] = bullet;
        bullet->next_drawn = nullptr;
        m_Pool.count++;
        FrameTimer_Tick(&bullet->timer, speed);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (m_Input->hides_bullets) {
        return CHAIN_CONTINUE;
    }
    for (int32_t layer = 0; layer < BULLET_LAYER_COUNT; layer++) {
        BULLET *next = m_Pool.layers[layer];
        while (next != nullptr) {
            BULLET *const bullet = next;
            next = bullet->next_drawn;
            ANM_VM *const vm = &bullet->sprite;
            vm->pos = Playfield_ToScreen(bullet->pos);
            if (vm->flag_27) {
                vm->rotation.z =
                    Angle_AddNormalizeWide(bullet->angle, MATH_PI / 2.0f);
                vm->rotation_changed = true;
            }
            Anm_DrawSprite(vm, Render_GetDraw());
        }
    }
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    Chain_Remove(&m_DrawElem);
    BulletPool_Reset();
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Input = nullptr;
}

static BULLET *M_FindFree(void)
{
    BULLET *bullet = m_Pool.next_free;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (bullet->state == BULLET_FREE) {
            return bullet;
        }
        bullet++;
        if (bullet == &m_Pool.bullets[BULLET_COUNT]) {
            bullet = m_Pool.bullets;
        }
    }
    return nullptr;
}

static float M_RandomBetween(const float high, const float low)
{
    const float range = high - low;
    const float unit =
        (float)((float)Random_U32() * 2.3283064365386962890625e-10);
    const float delta = unit * range;
    return low + delta;
}

static float M_CellAngle(
    const BULLET_SHOOTER *const shooter, const int32_t column,
    const int32_t row, const float aim, float *const speed)
{
    float angle = 0.0f;
    switch (shooter->aim) {
    case BULLET_AIM_FAN_AT_PLAYER:
    case BULLET_AIM_FAN:
        if ((shooter->columns & 1) != 0) {
            angle = ((column + 1) / 2) * shooter->angle2 + 0.0f;
        } else {
            angle = (float)(shooter->angle2 * 0.5
                            + (column / 2) * shooter->angle2 + 0.0f);
        }
        if ((column & 1) != 0) {
            angle = (float)(angle * -1.0);
        }
        if (shooter->aim == BULLET_AIM_FAN_AT_PLAYER) {
            angle += aim;
        }
        angle = shooter->angle1 + angle;
        break;
    case BULLET_AIM_RING_AT_PLAYER:
    case BULLET_AIM_RING:
    case BULLET_AIM_RING_OFFSET_AT_PLAYER:
    case BULLET_AIM_RING_OFFSET:
    case BULLET_AIM_RING_RANDOM_SPEED: {
        if (shooter->aim == BULLET_AIM_RING_AT_PLAYER
            || shooter->aim == BULLET_AIM_RING_OFFSET_AT_PLAYER) {
            angle = aim + 0.0f;
        }
        if (shooter->aim == BULLET_AIM_RING_OFFSET_AT_PLAYER
            || shooter->aim == BULLET_AIM_RING_OFFSET) {
            angle = MATH_PI / shooter->columns + angle;
        }
        if (shooter->aim == BULLET_AIM_RING_RANDOM_SPEED) {
            *speed = M_RandomBetween(shooter->speed1, shooter->speed2);
        }
        // Computes each step in float, as retail's 24-bit x87 does.
        const float ring = column * MATH_TWO_PI / shooter->columns + angle;
        angle = shooter->angle2 * row + shooter->angle1 + ring;
        break;
    }
    case BULLET_AIM_RANDOM_ANGLE:
        angle = M_RandomBetween(shooter->angle1, shooter->angle2);
        break;
    case BULLET_AIM_RANDOM:
        angle = M_RandomBetween(shooter->angle1, shooter->angle2);
        *speed = M_RandomBetween(shooter->speed1, shooter->speed2);
        break;
    }
    return angle;
}

static int32_t M_FireCell(
    const BULLET_SHOOTER *const shooter, const int32_t column,
    const int32_t row, const float aim)
{
    BULLET *const bullet = M_FindFree();
    if (bullet == nullptr) {
        return 1;
    }
    float speed = shooter->speed1;
    if (shooter->rows > 1) {
        const float drop = (shooter->speed1 - shooter->speed2) * row;
        speed = shooter->speed1 - drop / shooter->rows;
    }
    const float angle = M_CellAngle(shooter, column, row, aim, &speed);
    bullet->speed = speed;
    bullet->angle = Angle_AddNormalizeWide(angle, 0.0f);
    bullet->pos = shooter->pos;
    if (shooter->spawn_distance != 0.0f) {
        VEC3 offset = {};
        M_SetPolar(&offset, bullet->angle, shooter->spawn_distance);
        bullet->pos.x += offset.x;
        bullet->pos.y += offset.y;
    }
    bullet->pos.z = 0.1f;
    if (m_Pool.spawn_distance_squared > 0.0f) {
        const float dx = bullet->pos.x - m_Input->player_pos->x;
        const float dy = bullet->pos.y - m_Input->player_pos->y;
        const float distance = dx * dx + dy * dy;
        if (m_Pool.spawn_distance_squared > distance) {
            return -1;
        }
    }
    bullet->state = BULLET_FLYING;
    FrameTimer_Reset(&bullet->timer);
    FrameTimer_Reset(&bullet->auxiliary_timer);
    M_SetPolar(&bullet->velocity, angle, speed);
    bullet->color = shooter->color;
    bullet->type = shooter->type;
    bullet->harmful = true;
    bullet->grazed = false;
    bullet->removed = false;
    bullet->converted = false;
    M_StartSprite(bullet, g_BulletTypes[shooter->type].script);
    bullet->circle_hitbox = g_BulletTypes[shooter->type].cancel_kind == 2;
    bullet->cancel_script = M_CancelScript(shooter->type, shooter->color);
    bullet->layer = g_BulletTypes[shooter->type].layer;
    bullet->sound = shooter->bullet_sound;
    bullet->keep_outside_frames = M_FIRE_OUTSIDE_FRAMES;
    const float hitbox = g_BulletTypes[shooter->type].hitbox_size;
    bullet->hitbox_size = (VEC2) { hitbox, hitbox };
    int16_t interrupt = M_SPRITE_FLY;
    if (shooter->commands[0].flag == BULLET_FLAG_SPAWN) {
        interrupt =
            (int16_t)((int16_t)shooter->commands[0].frames + M_SPRITE_SPAWN_1);
        bullet->state = BULLET_SPAWNING;
        bullet->pos = Vec3_Sub(bullet->pos, Vec3_Scale(bullet->velocity, 4.0f));
    }
    bullet->sprite.pending_interrupt = interrupt;
    memcpy(bullet->commands, shooter->commands, sizeof(bullet->commands));
    bullet->flags = shooter->flags;
    bullet->running = 0;
    bullet->next_command = shooter->first_command;
    M_RunCommands(bullet);
    Anm_Step(&bullet->sprite);
    BULLET *next = bullet + 1;
    m_Pool.next_free =
        next == &m_Pool.bullets[BULLET_COUNT] ? m_Pool.bullets : next;
    return 0;
}

static bool M_IsCancelRestricted(void)
{
    return *m_Input->spell_active
        && *m_Input->spell_id >= BULLET_RESTRICTED_SPELL_FIRST
        && *m_Input->spell_id <= BULLET_RESTRICTED_SPELL_LAST;
}

float BulletPool_ClearRadius(const float radius)
{
    return M_IsCancelRestricted() ? (float)(radius / 3.0) : radius;
}

static void M_ClearCircle(
    const VEC3 pos, float radius, const bool to_items,
    const bool spare_countdown)
{
    radius = BulletPool_ClearRadius(radius);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet)
            || (spare_countdown && bullet->countdown != 0)) {
            continue;
        }
        const float dx = bullet->pos.x - pos.x;
        const float dy = bullet->pos.y - pos.y;
        const float reach = bullet->hitbox_size.x * 0.5f + radius;
        if (dx * dx + dy * dy > reach * reach) {
            continue;
        }
        Bullet_Clear(bullet);
        if (to_items && !M_IsOutsideMargin(bullet->pos, 2.0f)) {
            M_DropItem(bullet->pos);
        }
    }
}

void Bullet_Clear(BULLET *const bullet)
{
    if (!M_IsCancellable(bullet)) {
        return;
    }
    bullet->state = BULLET_CANCELLED;
    bullet->sprite.pending_interrupt = M_SPRITE_CANCEL;
    if (M_IsOutsideMargin(bullet->pos, 8.0f)) {
        bullet->removed = true;
        return;
    }
    if (bullet->cancel_script >= 0) {
        M_SpawnEffect(bullet->cancel_script, bullet->pos);
    }
    FrameTimer_Reset(&bullet->timer);
}

RESULT BulletPool_Register(const BULLET_INPUT *const input)
{
    BulletPool_Remove();
    FAIL_IF(
        input == nullptr || input->player_pos == nullptr
            || input->check_rectangle == nullptr
            || input->check_circle == nullptr || input->spell_active == nullptr
            || input->spell_id == nullptr,
        "bullet player collision and spell owners are missing");
    MUST(Anm_LoadCached(BULLET_ANM_SLOT, "bullet.anm"));
    const ANM_FILE *const file = Anm_GetFile(BULLET_ANM_SLOT);
    for (int32_t type = 0; type < BULLET_TYPE_COUNT; type++) {
        FAIL_IF(
            g_BulletTypes[type].script >= file->script_count
                || file->scripts[g_BulletTypes[type].script].count == 0,
            "bullet script %d is missing", g_BulletTypes[type].script);
    }
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Pool.next_free = m_Pool.bullets;
    m_Input = input;
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Deleted;
    m_CalcElem.disabled = true;
    RESULT result = Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
    if (!IS_OK(result)) {
        BulletPool_Remove();
        return result;
    }
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_DrawElem.disabled = true;
    result = Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
    if (!IS_OK(result)) {
        BulletPool_Remove();
    }
    return result;
}

void BulletPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void BulletPool_SetEnabled(const bool enabled)
{
    m_CalcElem.disabled = !enabled;
    m_DrawElem.disabled = !enabled;
}

void BulletPool_Reset(void)
{
    Anm_RemoveFile(BULLET_ANM_SLOT);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        Anm_InitVm(&m_Pool.bullets[i].sprite);
    }
    memset(m_Pool.bullets, 0, sizeof(m_Pool.bullets));
    m_Pool.next_free = m_Pool.bullets;
}

void BulletPool_ResetShooter(BULLET_SHOOTER *const shooter)
{
    memset(shooter, 0, sizeof(*shooter));
    shooter->columns = 1;
    shooter->rows = 1;
    shooter->speed1 = 2.0f;
    shooter->sound = 7;
    shooter->bullet_sound = 0x18;
    shooter->flags =
        BULLET_FLAG_START_FAST | BULLET_FLAG_SPAWN | BULLET_FLAG_SOUND;
}

void BulletPool_FirePattern(const BULLET_SHOOTER *const shooter)
{
    const float aim = M_AngleTo(shooter->pos, *m_Input->player_pos);
    for (int32_t row = 0; row < shooter->rows; row++) {
        for (int32_t column = 0; column < shooter->columns; column++) {
            if (M_FireCell(shooter, column, row, aim) == 1) {
                goto full;
            }
        }
    }
full:
    if ((shooter->flags & BULLET_FLAG_SOUND) != 0) {
        Sound_PlayEffectAt(shooter->sound, shooter->pos.x);
    }
}

void BulletPool_SetSpawnDistanceSquared(const float distance_squared)
{
    m_Pool.spawn_distance_squared = distance_squared;
}

void BulletPool_ClearAll(void)
{
    if (M_IsCancelRestricted()) {
        return;
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        Bullet_Clear(&m_Pool.bullets[i]);
    }
}

void BulletPool_ClearAllButCountdown(void)
{
    if (M_IsCancelRestricted()) {
        return;
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (m_Pool.bullets[i].countdown == 0) {
            Bullet_Clear(&m_Pool.bullets[i]);
        }
    }
}

static uint32_t M_ClearTint(const BULLET *const bullet)
{
    const float width = bullet->sprite.sprite_data->width;
    const int32_t color = bullet->color;
    const uint32_t *tints = m_ClearTintsLarge;
    size_t count = ARRAY_SIZE(m_ClearTintsLarge);
    if (width <= M_CLEAR_SMALL_WIDTH) {
        tints = m_ClearTintsSmall;
        count = ARRAY_SIZE(m_ClearTintsSmall);
    } else if (width <= M_CLEAR_MEDIUM_WIDTH) {
        tints = m_ClearTintsMedium;
        count = ARRAY_SIZE(m_ClearTintsMedium);
    }
    ASSERT(color >= 0 && (size_t)color < count);
    return tints[color];
}

static void M_ClearRect(const bool items)
{
    if (M_IsCancelRestricted()) {
        return;
    }
    const VEC3 half = Vec3_Scale(m_Pool.clear_size, 0.5f);
    const VEC3 low = Vec3_Sub(m_Pool.clear_center, half);
    const VEC3 high = Vec3_Add(m_Pool.clear_center, half);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet)) {
            continue;
        }
        const double x_half = bullet->hitbox_size.x * 0.5;
        const double y_half = bullet->hitbox_size.y * 0.5;
        const float left = (float)(bullet->pos.x - x_half);
        const float top = (float)(bullet->pos.y - y_half);
        const float right = (float)(bullet->pos.x + x_half);
        const float bottom = (float)(bullet->pos.y + y_half);
        if (right < low.x || left > high.x || bottom < low.y || top > high.y) {
            continue;
        }
        bullet->removed = true;
        if (items) {
            M_DropItem(bullet->pos);
        }
        const ANM_ID id = M_SpawnEffect(M_CLEAR_SCRIPT, bullet->pos);
        ANM_VM *const vm = Anm_Find(id);
        if (vm != nullptr && bullet->sprite.sprite_data != nullptr) {
            vm->color = M_ClearTint(bullet);
        }
    }
}

void BulletPool_ClearRect(void)
{
    M_ClearRect(false);
}

void BulletPool_ClearRectToItems(void)
{
    M_ClearRect(true);
}

static bool M_FliesHarmful(const BULLET *const bullet)
{
    return bullet->harmful && bullet->state == BULLET_FLYING;
}

static bool M_FliesOfScript(const BULLET *const bullet, const int32_t script)
{
    return M_FliesHarmful(bullet)
        && g_BulletTypes[bullet->type].script == script;
}

void BulletPool_Reverse(const VEC3 pos, const float speed, const float diameter)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_FliesOfScript(bullet, M_REVERSED_SCRIPT)) {
            continue;
        }
        bullet->speed = -speed;
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
        const float dx = pos.x - bullet->pos.x;
        const float dy = pos.y - bullet->pos.y;
        const float distance = dx * dx + dy * dy;
        if (distance < diameter * diameter * 0.25f) {
            Bullet_Clear(bullet);
        }
    }
}

const BULLET *BulletPool_NextOfScript(
    const BULLET *const previous, const int32_t script)
{
    const int32_t start =
        previous == nullptr ? 0 : (int32_t)(previous - m_Pool.bullets) + 1;
    for (int32_t i = start; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &m_Pool.bullets[i];
        if (M_FliesOfScript(bullet, script)) {
            return bullet;
        }
    }
    return nullptr;
}

void BulletPool_ClearCircle(const VEC3 pos, const float radius)
{
    M_ClearCircle(pos, radius, false, false);
}

void BulletPool_ClearCircleToItems(const VEC3 pos, const float radius)
{
    M_ClearCircle(pos, radius, true, false);
}

void BulletPool_ClearCircleButCountdown(
    const VEC3 pos, const float radius, const bool items)
{
    M_ClearCircle(pos, radius, items, true);
}

int32_t BulletPool_CountNearby(const VEC3 pos, float radius)
{
    radius *= radius;
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet)) {
            continue;
        }
        VEC2 left = {
            (float)(bullet->pos.x - bullet->hitbox_size.x * 0.5),
            (float)(bullet->pos.y - bullet->hitbox_size.y * 0.5),
        };
        VEC2 right = {
            (float)(bullet->pos.x + bullet->hitbox_size.x * 0.5),
            (float)(bullet->pos.y + bullet->hitbox_size.y * 0.5),
        };
        const VEC2 corners[4] = {
            left,
            {
                left.x,
                left.y + bullet->hitbox_size.y,
            },
            right,
            {
                right.x,
                right.y - bullet->hitbox_size.y,
            },
        };
        bool outside = true;
        for (int32_t c = 0; c < 4; c++) {
            const float dx = pos.x - corners[c].x;
            const float dy = pos.y - corners[c].y;
            const float distance = dx * dx + dy * dy;
            if (!(distance > radius)) {
                outside = false;
            }
        }
        if (outside || bullet->sprite.sprite_data == nullptr) {
            continue;
        }
        const float width = bullet->sprite.sprite_data->width;
        if (width <= 8.0f) {
            count++;
        } else if (width <= 16.0f) {
            count++;
        } else if (width <= 32.0f) {
            count += 4;
        } else if (width <= 64.0f) {
            count += 10;
        }
    }
    return count;
}

void BulletPool_ClearCircleWithRetaliation(
    const VEC3 pos, float radius, const bool items, PLAYER_SHOTS *const shots)
{
    if (M_IsCancelRestricted()) {
        radius = (float)(radius / 3.0);
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet) || bullet->countdown != 0) {
            continue;
        }
        const float dx = bullet->pos.x - pos.x;
        const float dy = bullet->pos.y - pos.y;
        const float reach = (float)(bullet->hitbox_size.x * 0.5 + radius);
        if (dx * dx + dy * dy > reach * reach) {
            continue;
        }
        Bullet_Clear(bullet);
        if (!M_IsOutsideMargin(bullet->pos, 2.0f)) {
            const float angle =
                Angle_Normalize((float)(bullet->angle + (double)MATH_PI));
            Player_FireRetaliationShot(shots, bullet->pos, angle);
            if (items) {
                M_DropItem(bullet->pos);
            }
        }
    }
}

void BulletPool_ClearBand(const VEC3 pos, float half_width, const bool items)
{
    if (M_IsCancelRestricted()) {
        half_width = (float)(half_width / 3.0);
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet) || bullet->countdown != 0) {
            continue;
        }
        if (bullet->pos.x < pos.x - half_width
            || bullet->pos.x > pos.x + half_width || bullet->pos.y > pos.y) {
            continue;
        }
        Bullet_Clear(bullet);
        if (items && !M_IsOutsideMargin(bullet->pos, 2.0f)) {
            M_DropItem(bullet->pos);
        }
    }
}

// Turns bullet into a field bullet of color, with a hitbox scale times
// the type's, and plays the conversion sound.
static void M_Convert(
    BULLET *const bullet, const int16_t color, const float scale)
{
    Sound_PlayEffectAt(SOUND_EFFECT_KIRA_0, bullet->pos.x);
    bullet->converted = true;
    const double size = g_BulletTypes[M_FIELD_TYPE].hitbox_size;
    M_Restyle(bullet, M_FIELD_TYPE, color, (float)(size * (double)scale));
    bullet->sprite.pending_interrupt = M_RESTYLE_INTERRUPT;
}

// Turns a field bullet back into a plain one of color.
static void M_Unconvert(BULLET *const bullet, const int16_t color)
{
    bullet->converted = false;
    const float size = g_BulletTypes[M_PLAIN_TYPE].hitbox_size;
    M_Restyle(bullet, M_PLAIN_TYPE, color, size);
    bullet->sprite.pending_interrupt = M_RESTYLE_INTERRUPT;
}

// Pairs each plain bullet color, first, with the color it takes as a
// radial field bullet. A color in no pair goes by the last pair.
static const int16_t m_RadialColors[][2] = { { 6, 1 }, { 13, 3 }, { 2, 0 } };

// Returns the color that a bullet of color takes when the radial
// conversion turns it into a field bullet, or with to_field false, back.
static int16_t M_RadialColor(const int16_t color, const bool to_field)
{
    const size_t to = to_field ? 1 : 0;
    const size_t last = ARRAY_SIZE(m_RadialColors) - 1;
    for (size_t i = 0; i < last; i++) {
        if (m_RadialColors[i][1 - to] == color) {
            return m_RadialColors[i][to];
        }
    }
    return m_RadialColors[last][to];
}

void BulletPool_ConvertRadial(const VEC3 center, const float radius)
{
    const double edge = (double)radius - M_RADIAL_INSET;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_FliesHarmful(bullet)) {
            continue;
        }
        const float dx = bullet->pos.x - center.x;
        const float dy = bullet->pos.y - center.y;
        const float distance_squared = dx * dx + dy * dy;
        const int16_t color = bullet->color;
        if (distance_squared >= edge * edge) {
            if (bullet->converted) {
                M_Unconvert(bullet, M_RadialColor(color, false));
            }
        } else if (!bullet->converted) {
            const int16_t field = M_RadialColor(color, true);
            M_Convert(bullet, field, M_RADIAL_FIELD_SCALE);
        }
    }
}

void BulletPool_ConvertAngular(
    const float paired_angle, const float other_angle, const float width)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_FliesHarmful(bullet)) {
            continue;
        }
        // Colors 1 and 6 form the paired group, every other color the
        // other group. A plain paired bullet is 6 and a field one 1; the
        // other group's are 2 and 0.
        const bool paired = bullet->color == 6 || bullet->color == 1;
        // The original sets the type first, even on bullets that stay.
        bullet->type = paired ? 1 : 0;
        const float angle = paired ? paired_angle : other_angle;
        const float distance =
            (float)fabs(Angle_WrappedDifference(bullet->angle, angle));
        if (distance > width) {
            if (bullet->converted) {
                M_Unconvert(bullet, paired ? 6 : 2);
            }
        } else if (!bullet->converted) {
            M_Convert(bullet, paired ? 1 : 0, M_ANGULAR_FIELD_SCALE);
        }
    }
}

void BulletPool_ClearBeam(
    const VEC3 pos, const float angle, const int16_t color)
{
    // Turns each bullet's offset from pos by pi minus angle, so the beam
    // runs along x from 0 to M_BEAM_LENGTH.
    const float rotation = (float)-(angle - (double)MATH_PI);
    const float sine = X87_Sin(rotation);
    const float cosine = X87_Cos(rotation);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_FliesHarmful(bullet) || bullet->color != color) {
            continue;
        }
        const float x = pos.x - bullet->pos.x;
        const float y = pos.y - bullet->pos.y;
        const float along = x * cosine - sine * y;
        const float across = x * sine + y * cosine;
        const bool on_length = along >= 0.0f && along <= M_BEAM_LENGTH;
        const bool on_width =
            across >= -M_BEAM_HALF_WIDTH && across <= M_BEAM_HALF_WIDTH;
        if (on_length && on_width) {
            Bullet_Clear(bullet);
        }
    }
}
