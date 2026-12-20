#include "th09/bullet_pool.h"

#include "th09/anm.h"
#include "th09/effect_pool.h"
#include "th09/game_time.h"
#include "th09/player.h"
#include "th09/playfield.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 0xc
#define M_DRAW_PRIORITY 0x15
#define M_SET_UP_TYPE_COUNT 23
#define M_OUT_OF_BOUNDS_FRAMES 0x80
#define M_START_FAST_FRAMES 16
#define M_FIRST_LASER_SCRIPT (EFFECT_FIRST_SCRIPT + 10)
#define M_LASER_ORIGIN_SPRITE (EFFECT_FIRST_SCRIPT + 0x92)
#define M_LASER_GROW_FRAMES 30
#define M_LASER_MAX_START 640.0f
// The wraps keep th08's play area, from 0 to 384 wide.
#define M_WRAP_WIDTH 384.0f
#define M_PLAY_HEIGHT 448.0f
// How long BulletPool_Scatter holds the bullets and then speeds them up,
// and the color it gives the small ones.
#define M_SCATTER_FRAMES 60
#define M_SCATTER_COLOR 15
// The original compares the sprite height to 16.0f: <= to recolor, and
// its bit pattern for equality to turn a bullet to type 0.
#define M_SCATTER_SMALL_HEIGHT 16.0f
// The other side keeps the color of types from this sprite on.
#define M_SCATTER_UNCOLORED_SPRITE (EFFECT_FIRST_SCRIPT + 0x157)

#define M_TURNS                                                                \
    (BULLET_FLAG_TURN | BULLET_FLAG_TURN_AT_PLAYER | BULLET_FLAG_TURN_TO       \
     | BULLET_FLAG_BOUNCE | BULLET_FLAG_BOUNCE_NO_BOTTOM)
#define M_BOUNCES (BULLET_FLAG_BOUNCE | BULLET_FLAG_BOUNCE_NO_BOTTOM)

typedef enum {
    M_SCRIPT_FLYING = 0,
    M_SCRIPT_SPAWNING = 1,
    M_SCRIPT_FADING = 4,
    M_SCRIPT_COUNT = 5,
} M_SCRIPT;

typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    SIDE_ID side;
} M_ELEMS;

// Hold the scripts of each type, from etama.anm's first.
static const int32_t m_TypeScripts[M_SET_UP_TYPE_COUNT][M_SCRIPT_COUNT] = {
    { 0, 18, 19, 20, 15 },   { 1, 21, 22, 23, 16 },   { 2, 21, 22, 23, 16 },
    { 3, 21, 22, 23, 16 },   { 4, 21, 22, 23, 16 },   { 5, 21, 22, 23, 16 },
    { 6, 21, 22, 23, 16 },   { 7, 24, 24, 24, 17 },   { 8, 24, 24, 24, 17 },
    { 9, 24, 24, 24, 17 },   { 25, 27, 27, 27, 26 },  { 96, 21, 22, 23, 16 },
    { 97, 21, 22, 23, 16 },  { 98, 21, 22, 23, 16 },  { 99, 24, 24, 24, 17 },
    { 100, 24, 24, 24, 17 }, { 101, 21, 22, 23, 16 }, { 102, 21, 22, 23, 16 },
    { 103, 24, 24, 24, 17 }, { 104, 24, 24, 24, 17 }, { 105, 24, 24, 24, 17 },
    { 106, 21, 22, 23, 16 }, { 107, 24, 24, 24, 17 },
};

// Hold the sprite offsets of the colors, for sprites up to 16 high and up
// to 32 high.
static const int32_t m_ColorOffsets16[] = {
    0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 0,
};

static const int32_t m_ColorOffsets32[] = {
    0, 1, 1, 2, 2, 3, 4, 0,
};

static const BULLET_FLAG m_SpawnFlags[BULLET_SPAWN_SPRITE_COUNT] = {
    BULLET_FLAG_SPAWN_1,
    BULLET_FLAG_SPAWN_2,
    BULLET_FLAG_SPAWN_3,
};

static const float m_SpawnDivisors[BULLET_SPAWN_SPRITE_COUNT] = {
    2.0f,
    2.5f,
    3.0f,
};

// The first slot and the size of each set.
static const int32_t m_SetFirst[BULLET_SET_COUNT] = { 0, BULLET_ATTACK_COUNT };
static const int32_t m_SetCount[BULLET_SET_COUNT] = {
    BULLET_ATTACK_COUNT,
    BULLET_SCRIPT_COUNT,
};

static BULLET_POOL m_Pools[SIDE_SHARED];
static M_ELEMS m_Elems[SIDE_SHARED];
static LASER m_SpareLaser;

const BULLET_POOL *const g_BulletPools = m_Pools;

static BULLET_POOL *M_Get(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
    return &m_Pools[side];
}

static SIDE_ID M_SideOf(const BULLET *const bullet)
{
    return bullet >= m_Pools[SIDE_P2].bullets ? SIDE_P2 : SIDE_P1;
}

// Returns v / f as D3DX does: multiplied by the reciprocal of f.
static VEC3 M_Div(const VEC3 v, const float f)
{
    return Vec3_Scale(v, 1.0f / f);
}

static void M_SetVelocity(VEC3 *const v, const float angle, const float speed)
{
    X87_SinCosScale(angle, speed, &v->x, &v->y);
}

static bool M_IsRunning(const ANM_VM *const vm)
{
    return vm->script != nullptr && vm->pc >= 0;
}

static void M_Free(BULLET *const bullet)
{
    bullet->state = BULLET_FREE;
    Timer_Set(&bullet->timer, 0);
}

static void M_CopySprite(ANM_VM *const dst, const ANM_VM *const src)
{
    *dst = *src;
    Anm_RenewPresentation(dst);
}

// Shows the sprite of src in color on dst, a spawn or fade sprite of
// bullet, unless dst shows src's sprite plus color already. The height of
// the flying sprite selects the offsets.
static void M_SetColorSprite(
    const BULLET *const bullet, ANM_VM *const dst, const ANM_VM *const src,
    const int32_t color)
{
    if (dst->sprite == src->sprite + color) {
        return;
    }
    const float height = bullet->sprites.flying.sprite_data->height;
    if (height <= 16.0f) {
        ASSERT(color >= 0 && color < (int32_t)ARRAY_SIZE(m_ColorOffsets16));
        Anm_SetSprite(dst, src->sprite + m_ColorOffsets16[color]);
    } else if (height <= 32.0f) {
        ASSERT(color >= 0 && color < (int32_t)ARRAY_SIZE(m_ColorOffsets32));
        Anm_SetSprite(dst, src->sprite + m_ColorOffsets32[color]);
    } else {
        Anm_SetSprite(dst, src->sprite + color);
    }
}

// Returns the first free bullet of set on side, or nullptr.
static BULLET *M_FindFree(BULLET_POOL *const pool, const BULLET_SET set)
{
    BULLET *const first = &pool->bullets[m_SetFirst[set]];
    for (int32_t i = 0; i < m_SetCount[set]; i++) {
        if (first[i].state == BULLET_FREE) {
            return &first[i];
        }
    }
    return nullptr;
}

// Returns the angle of the bullet at column col and row row, and sets
// *speed to its speed. Each term is added on its own, in the original's
// order, so that the float roundings match.
static float M_Aim(
    const BULLET_SHOOTER *const shooter, const int32_t col, const int32_t row,
    const float aim_angle, float *const speed)
{
    float angle = 0.0f;
    switch (shooter->aim) {
    case BULLET_AIM_FAN_AT_PLAYER:
    case BULLET_AIM_FAN:
        if ((shooter->columns & 1) != 0) {
            angle += (float)((col + 1) / 2) * shooter->angle2;
        } else {
            angle += ((float)(col / 2) + 0.5f) * shooter->angle2;
        }
        if ((col & 1) != 0) {
            angle *= -1.0f;
        }
        if (shooter->aim == BULLET_AIM_FAN_AT_PLAYER) {
            angle += aim_angle;
        }
        angle += shooter->angle1;
        break;
    case BULLET_AIM_RING_AT_PLAYER:
        angle += aim_angle;
        [[fallthrough]];
    case BULLET_AIM_RING:
        angle += (float)col * MATH_TWO_PI / (float)shooter->columns;
        angle += (float)row * shooter->angle2;
        angle += shooter->angle1;
        break;
    case BULLET_AIM_RING_OFFSET_AT_PLAYER:
        angle += aim_angle;
        [[fallthrough]];
    case BULLET_AIM_RING_OFFSET:
        angle += MATH_PI / (float)shooter->columns;
        angle += (float)col * MATH_TWO_PI / (float)shooter->columns;
        angle += shooter->angle1;
        break;
    case BULLET_AIM_RANDOM_ANGLE:
        angle = Random_F32InRange(shooter->angle1 - shooter->angle2)
            + shooter->angle2;
        break;
    case BULLET_AIM_RING_RANDOM_SPEED:
        *speed = Random_F32InRange(shooter->speed1 - shooter->speed2)
            + shooter->speed2;
        angle += (float)col * MATH_TWO_PI / (float)shooter->columns;
        angle += (float)row * shooter->angle2;
        angle += shooter->angle1;
        break;
    case BULLET_AIM_RANDOM:
        angle = Random_F32InRange(shooter->angle1 - shooter->angle2)
            + shooter->angle2;
        *speed = Random_F32InRange(shooter->speed1 - shooter->speed2)
            + shooter->speed2;
        break;
    default:
        break;
    }
    return angle;
}

static void M_PlaySound(const BULLET *const bullet)
{
    if (bullet->sound >= 0) {
        Sound_PlayEffect(bullet->sound);
    }
}

static void M_SetType(
    BULLET *const bullet, const int32_t type, const int32_t color)
{
    ASSERT(type >= 0 && type < BULLET_TYPE_COUNT);
    bullet->sprites = M_Get(M_SideOf(bullet))->types[type];
    Anm_RenewPresentation(&bullet->sprites.flying);
    for (int32_t i = 0; i < BULLET_SPAWN_SPRITE_COUNT; i++) {
        Anm_RenewPresentation(&bullet->sprites.spawning[i]);
    }
    Anm_RenewPresentation(&bullet->sprites.fading);
    Anm_SetSprite(
        &bullet->sprites.flying, bullet->sprites.flying.sprite + color);
}

// Fires the pattern of the BULLET_FLAG_FIRE command at next_command and of
// the command after it. Returns whether the bullet fades after it.
static bool M_FireFromBullet(BULLET *const bullet)
{
    ASSERT(bullet->next_command + 1 < BULLET_COMMAND_COUNT);
    const BULLET_COMMAND *const first = &bullet->commands[bullet->next_command];
    BULLET_SHOOTER shooter;
    BulletPool_ResetShooter(&shooter);
    shooter.pos = bullet->pos;
    const uint32_t bits = (uint32_t)first->frames;
    shooter.aim = (BULLET_AIM)((bits & 0x7f000000u) >> 24);
    shooter.type = (int16_t)((bits & 0xff0000u) >> 16);
    shooter.color = (int16_t)((bits & 0xff00u) >> 8);
    shooter.first_command = (int32_t)(bits & 0xffu);
    shooter.columns = (int16_t)first->count;
    shooter.speed1 = first->args[0];
    shooter.speed2 = first->args[1];
    bullet->next_command++;
    const BULLET_COMMAND *const second = first + 1;
    shooter.rows = (int16_t)second->frames;
    shooter.flags = second->count;
    shooter.angle1 = second->args[0];
    shooter.angle2 = second->args[1];
    memcpy(shooter.commands, bullet->commands, sizeof(shooter.commands));
    BulletPool_FirePattern(M_SideOf(bullet), BULLET_SET_ATTACK, &shooter);
    bullet->next_command++;
    return (bits & 0x80000000u) != 0;
}

// Starts the commands of bullet from next_command on, up to the first
// that starts a behavior or has to wait.
static void M_RunCommands(BULLET *const bullet)
{
    while (bullet->next_command < BULLET_COMMAND_COUNT) {
        const BULLET_COMMAND *const command =
            &bullet->commands[bullet->next_command];
        if (command->flag == 0
            || (!command->concurrent && bullet->running != 0)) {
            return;
        }
        if ((bullet->flags & command->flag) == 0) {
            bullet->next_command++;
            continue;
        }
        switch (command->flag) {
        case BULLET_FLAG_START_FAST:
            bullet->running |= BULLET_FLAG_START_FAST;
            Timer_Set(&bullet->start_fast.timer, 0);
            break;
        case BULLET_FLAG_ACCELERATE: {
            bullet->running |= BULLET_FLAG_ACCELERATE;
            const float angle =
                command->args[1] > -990.0f ? command->args[1] : bullet->angle;
            Timer_Set(&bullet->accelerate.timer, 0);
            bullet->accelerate.frames = command->frames;
            M_SetVelocity(
                &bullet->accelerate.accel, angle,
                GameTime_GetSpeed() * command->args[0]);
            if (bullet->next_command != 0) {
                M_PlaySound(bullet);
            }
            break;
        }
        case BULLET_FLAG_CURVE:
            bullet->running |= BULLET_FLAG_CURVE;
            bullet->curve.speed = command->args[0];
            bullet->curve.angle = command->args[1];
            Timer_Set(&bullet->curve.timer, 0);
            bullet->curve.frames = command->frames;
            if (bullet->next_command != 0) {
                M_PlaySound(bullet);
            }
            break;
        case BULLET_FLAG_TURN:
        case BULLET_FLAG_TURN_AT_PLAYER:
        case BULLET_FLAG_TURN_TO:
            bullet->running |= command->flag;
            bullet->turn.angle = command->args[0];
            bullet->turn.speed =
                command->args[1] > -999.0f ? command->args[1] : bullet->speed;
            Timer_Set(&bullet->turn.timer, 0);
            bullet->turn.frames = command->frames;
            bullet->turn.max = command->count;
            bullet->turn.count = 0;
            break;
        case BULLET_FLAG_BOUNCE:
        case BULLET_FLAG_BOUNCE_NO_BOTTOM:
            bullet->running |= command->flag;
            bullet->bounce.speed =
                command->args[0] >= 0.0f ? command->args[0] : bullet->speed;
            bullet->bounce.max = command->frames;
            bullet->bounce.count = 0;
            break;
        case BULLET_FLAG_WRAP_X:
        case BULLET_FLAG_WRAP_Y:
            bullet->running |= command->flag;
            Timer_Set(&bullet->wrap.timer, command->frames);
            break;
        case BULLET_FLAG_WAIT:
            bullet->running |= command->flag;
            Timer_Set(&bullet->wait.timer, command->frames);
            break;
        case BULLET_FLAG_STAY_OUTSIDE:
            bullet->keep_outside_frames = command->frames;
            bullet->next_command++;
            continue;
        case BULLET_FLAG_CHANGE_TYPE:
            M_SetType(bullet, command->frames, command->count);
            bullet->next_command++;
            continue;
        case BULLET_FLAG_FADE:
            bullet->state = BULLET_FADING;
            break;
        case BULLET_FLAG_PLAY_SOUND:
            Sound_PlayEffectAt(command->frames, bullet->pos.x);
            bullet->next_command++;
            continue;
        case BULLET_FLAG_FIRE:
            if (!M_FireFromBullet(bullet)) {
                continue;
            }
            // Fades, and skips the command after the pair.
            bullet->state = BULLET_FADING;
            break;
        default:
            break;
        }
        bullet->next_command++;
        return;
    }
}

static void M_Spawn(
    BULLET *const bullet, const BULLET_SHOOTER *const shooter,
    const BULLET_SPRITES *const type, const int32_t col, const int32_t row,
    const float aim_angle)
{
    float speed = shooter->speed1;
    if (shooter->rows > 1) {
        speed = shooter->speed1
            - (shooter->speed1 - shooter->speed2) * (float)row
                / (float)shooter->rows;
    }
    const float angle = M_Aim(shooter, col, row, aim_angle, &speed);
    bullet->state = BULLET_FLYING;
    bullet->grazed = false;
    Timer_Set(&bullet->timer, 0);
    bullet->harmless = false;
    bullet->doubled = false;
    bullet->speed = speed;
    bullet->angle = Angle_AddNormalize(angle, 0.0f);
    bullet->sent_count = shooter->sent_count;
    bullet->pos = shooter->pos;
    bullet->pos.z = 0.1f;
    // Takes the angle before it is normalized.
    M_SetVelocity(&bullet->velocity, angle, GameTime_GetSpeed() * speed);
    bullet->pattern_state = 0;
    M_CopySprite(&bullet->sprites.flying, &type->flying);
    M_CopySprite(&bullet->sprites.fading, &type->fading);
    bullet->type = shooter->type;
    bullet->color = shooter->color;
    bullet->sprites.first_sprite = type->first_sprite;
    bullet->sprites.hitbox_size = type->hitbox_size;
    bullet->sprites.size_class = type->size_class;
    bullet->sound = shooter->bullet_sound;
    bullet->keep_outside_frames = 0;
    if (bullet->sprites.flying.sprite != type->flying.sprite + shooter->color) {
        Anm_SetSprite(
            &bullet->sprites.flying, type->flying.sprite + shooter->color);
    }
    M_SetColorSprite(
        bullet, &bullet->sprites.fading, &type->fading, shooter->color);
    for (int32_t i = 0; i < BULLET_SPAWN_SPRITE_COUNT; i++) {
        if ((shooter->flags & m_SpawnFlags[i]) != 0) {
            ANM_VM *const vm = &bullet->sprites.spawning[i];
            M_CopySprite(vm, &type->spawning[i]);
            M_SetColorSprite(bullet, vm, &type->spawning[i], shooter->color);
            bullet->state = (BULLET_STATE)(BULLET_SPAWNING_1 + i);
            bullet->pos =
                Vec3_Sub(bullet->pos, Vec3_Scale(bullet->velocity, 4.0f));
            break;
        }
    }
    memcpy(bullet->commands, shooter->commands, sizeof(bullet->commands));
    bullet->flags = (uint32_t)shooter->flags;
    bullet->running = 0;
    bullet->next_command = shooter->first_command;
    M_RunCommands(bullet);
}

static void M_StartFast(BULLET *const bullet)
{
    if (bullet->start_fast.timer.current <= M_START_FAST_FRAMES) {
        const float extra =
            5.0f - Timer_GetFloat(&bullet->start_fast.timer) * 5.0f / 16.0f;
        M_SetVelocity(
            &bullet->velocity, bullet->angle,
            (extra + bullet->speed) * GameTime_GetSpeed());
    } else {
        bullet->running ^= BULLET_FLAG_START_FAST;
    }
    Timer_TickAt(&bullet->start_fast.timer, GameTime_GetSpeed());
}

static void M_Accelerate(BULLET *const bullet)
{
    if (bullet->accelerate.timer.current >= bullet->accelerate.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_ACCELERATE;
    } else {
        bullet->velocity = Vec3_Add(
            bullet->velocity,
            Vec3_Scale(bullet->accelerate.accel, GameTime_GetSpeed()));
        if (fabsf(bullet->velocity.x) > 0.0001f
            || fabsf(bullet->velocity.y) > 0.0001f) {
            bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
        }
    }
    Timer_TickAt(&bullet->accelerate.timer, GameTime_GetSpeed());
}

static void M_Curve(BULLET *const bullet)
{
    if (bullet->curve.timer.current >= bullet->curve.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_CURVE;
    } else {
        bullet->angle = Angle_AddNormalize(
            bullet->angle, GameTime_GetSpeed() * bullet->curve.angle);
        bullet->speed =
            GameTime_GetSpeed() * bullet->curve.speed + bullet->speed;
        M_SetVelocity(
            &bullet->velocity, bullet->angle,
            GameTime_GetSpeed() * bullet->speed);
    }
    Timer_TickAt(&bullet->curve.timer, GameTime_GetSpeed());
}

// Runs the turn of flag. The turns share their state, so each running
// turn ticks the same timer.
static void M_Turn(BULLET *const bullet, const BULLET_FLAG flag)
{
    float speed;
    if (bullet->turn.timer.current >= bullet->turn.frames) {
        M_PlaySound(bullet);
        bullet->turn.count++;
        if (bullet->turn.count >= bullet->turn.max) {
            bullet->running &= ~(uint32_t)flag;
        }
        switch (flag) {
        case BULLET_FLAG_TURN:
            bullet->angle += bullet->turn.angle;
            break;
        case BULLET_FLAG_TURN_TO:
            bullet->angle = bullet->turn.angle;
            break;
        default: {
            const float to = Player_GetAngleFrom(M_SideOf(bullet), bullet->pos);
            bullet->angle = Angle_AddNormalize(to, bullet->turn.angle);
            break;
        }
        }
        bullet->speed = bullet->turn.speed;
        speed = bullet->speed;
        Timer_Set(&bullet->turn.timer, 0);
    } else {
        speed = bullet->speed
            - Timer_GetFloat(&bullet->turn.timer) * bullet->speed
                / (float)bullet->turn.frames;
    }
    M_SetVelocity(
        &bullet->velocity, bullet->angle, GameTime_GetSpeed() * speed);
    Timer_TickAt(&bullet->turn.timer, GameTime_GetSpeed());
}

static bool M_IsInArea(const BULLET *const bullet)
{
    const ANM_SPRITE *const sprite = bullet->sprites.flying.sprite_data;
    return Playfield_IsInArea(
        bullet->pos.x, bullet->pos.y, sprite->width, sprite->height);
}

static void M_Bounce(BULLET *const bullet)
{
    if (M_IsInArea(bullet)) {
        return;
    }
    M_PlaySound(bullet);
    const PLAY_RECT *const area = &g_Playfield->area;
    if (bullet->pos.x < area->x || bullet->pos.x >= area->x + area->width) {
        bullet->angle = -bullet->angle - MATH_PI;
        bullet->angle = Angle_AddNormalize(bullet->angle, 0.0f);
    }
    if (bullet->pos.y < 0.0f
        || (bullet->pos.y >= M_PLAY_HEIGHT
            && (bullet->running & BULLET_FLAG_BOUNCE) != 0)) {
        bullet->angle = -bullet->angle;
    }
    bullet->speed = bullet->bounce.speed;
    M_SetVelocity(
        &bullet->velocity, bullet->angle, bullet->speed * GameTime_GetSpeed());
    bullet->bounce.count++;
    if (bullet->bounce.count >= bullet->bounce.max) {
        bullet->running &= ~(uint32_t)M_BOUNCES;
    }
}

// Counts down timer, or stops flag once it is out.
static void M_CountDown(
    BULLET *const bullet, TIMER *const timer, const BULLET_FLAG flag)
{
    if (timer->current <= 0) {
        bullet->running ^= flag;
    } else {
        Timer_SubAt(timer, 1, GameTime_GetSpeed());
    }
}

static void M_WrapX(BULLET *const bullet)
{
    if (bullet->pos.x < 0.0f) {
        bullet->pos.x += M_WRAP_WIDTH;
    } else if (bullet->pos.x > M_WRAP_WIDTH) {
        bullet->pos.x -= M_WRAP_WIDTH;
    }
    M_CountDown(bullet, &bullet->wrap.timer, BULLET_FLAG_WRAP_X);
}

static void M_WrapY(BULLET *const bullet)
{
    if (bullet->pos.y < 0.0f) {
        bullet->pos.y += M_PLAY_HEIGHT;
    } else if (bullet->pos.y > M_PLAY_HEIGHT) {
        bullet->pos.y -= M_PLAY_HEIGHT;
    }
    M_CountDown(bullet, &bullet->wrap.timer, BULLET_FLAG_WRAP_Y);
}

static void M_RunBehaviors(BULLET *const bullet)
{
    if ((bullet->running & BULLET_FLAG_START_FAST) != 0) {
        M_StartFast(bullet);
    }
    if ((bullet->running & BULLET_FLAG_ACCELERATE) != 0) {
        M_Accelerate(bullet);
    }
    if ((bullet->running & BULLET_FLAG_CURVE) != 0) {
        M_Curve(bullet);
    }
    if ((bullet->running & BULLET_FLAG_TURN) != 0) {
        M_Turn(bullet, BULLET_FLAG_TURN);
    }
    if ((bullet->running & BULLET_FLAG_TURN_TO) != 0) {
        M_Turn(bullet, BULLET_FLAG_TURN_TO);
    }
    if ((bullet->running & BULLET_FLAG_TURN_AT_PLAYER) != 0) {
        M_Turn(bullet, BULLET_FLAG_TURN_AT_PLAYER);
    }
    if ((bullet->running & M_BOUNCES) != 0) {
        M_Bounce(bullet);
    }
    if ((bullet->running & BULLET_FLAG_WRAP_X) != 0) {
        M_WrapX(bullet);
    }
    if ((bullet->running & BULLET_FLAG_WRAP_Y) != 0) {
        M_WrapY(bullet);
    }
    if ((bullet->running & BULLET_FLAG_WAIT) != 0) {
        M_CountDown(bullet, &bullet->wait.timer, BULLET_FLAG_WAIT);
    }
}

// Returns false when the bullet left the play area for good.
static bool M_TestBounds(BULLET *const bullet)
{
    if (M_IsInArea(bullet)) {
        bullet->out_of_bounds_frames = 0;
        return true;
    }
    if ((bullet->running & M_TURNS) != 0) {
        bullet->out_of_bounds_frames++;
        return bullet->out_of_bounds_frames < M_OUT_OF_BOUNDS_FRAMES;
    }
    if (bullet->out_of_bounds_frames == 0) {
        return false;
    }
    bullet->out_of_bounds_frames--;
    return true;
}

// Grazes the bullet, lets the hit areas clear it, or hands it to the
// player. A grazing bullet tests the hit areas a second time.
static void M_TestPlayer(const SIDE_ID side, BULLET *const bullet)
{
    const bool resists = (bullet->flags & BULLET_FLAG_RESIST_CLEAR) != 0;
    const PLAYER_BULLET_LOOK look = {
        .sprite = bullet->type,
        .color = bullet->color,
        .speed = bullet->speed,
        .side = (int16_t)side,
        .kind = (uint8_t)bullet->sent_count,
    };
    const VEC3 size = bullet->sprites.hitbox_size;
    if (!bullet->grazed) {
        const PLAYER_CONTACT graze =
            Player_CheckGraze(side, bullet->pos, size, &look);
        if (graze == PLAYER_CONTACT_CLEARED && !resists) {
            bullet->state = BULLET_FADING;
        }
        if (graze != PLAYER_CONTACT_BOX) {
            return;
        }
        bullet->grazed = true;
    }
    const PLAYER_CONTACT hit = Player_CheckHitAreas(side, bullet->pos, &look);
    if (hit != PLAYER_CONTACT_NONE && !resists) {
        bullet->state = BULLET_FADING;
        return;
    }
    Player_AddThreat(side, bullet->pos, size, bullet);
}

// Moves a flying bullet. Returns false when it left the play area for
// good, which frees it.
static bool M_Fly(const SIDE_ID side, BULLET *const bullet)
{
    M_RunCommands(bullet);
    if (bullet->running != 0) {
        M_RunBehaviors(bullet);
    }
    if (bullet->keep_outside_frames != 0) {
        bullet->keep_outside_frames--;
    }
    bullet->pos = Vec3_Add(bullet->pos, bullet->velocity);
    if (bullet->keep_outside_frames == 0 && !M_TestBounds(bullet)) {
        return false;
    }
    if (!bullet->harmless) {
        M_TestPlayer(side, bullet);
    }
    if (M_IsRunning(&bullet->sprites.flying)) {
        Anm_Step(&bullet->sprites.flying);
    }
    return true;
}

// Runs bullet for this frame. Returns false when it is freed.
static bool M_UpdateBullet(const SIDE_ID side, BULLET *const bullet)
{
    switch (bullet->state) {
    case BULLET_SPAWNING_1:
    case BULLET_SPAWNING_2:
    case BULLET_SPAWNING_3: {
        const int32_t i = bullet->state - BULLET_SPAWNING_1;
        bullet->pos =
            Vec3_Add(bullet->pos, M_Div(bullet->velocity, m_SpawnDivisors[i]));
        if (!Anm_Step(&bullet->sprites.spawning[i])) {
            return true;
        }
        bullet->state = BULLET_FLYING;
        Timer_Set(&bullet->timer, 0);
        return M_Fly(side, bullet);
    }
    case BULLET_FLYING:
        return M_Fly(side, bullet);
    case BULLET_FADING:
        bullet->pos = Vec3_Add(bullet->pos, M_Div(bullet->velocity, 2.0f));
        return !Anm_Step(&bullet->sprites.fading);
    default:
        return true;
    }
}

// Sets the alpha of the beam from the timer over start_frames. The ending
// uses start_frames too, so the beam fades in again as it ends.
static void M_FadeLaser(LASER *const laser)
{
    int32_t alpha = X87_Ftol(
        Timer_GetFloat(&laser->timer) * 255.0f / (float)laser->start_frames);
    if (alpha > 0xff) {
        alpha = 0xff;
    }
    laser->beam.color = (uint32_t)alpha << 24;
}

// Runs laser for this frame and hands it to the player while it hits.
// Returns false when it ended, which skips the rest of its frame.
static bool M_UpdateLaser(const SIDE_ID side, LASER *const laser)
{
    laser->end_offset = GameTime_GetSpeed() * laser->speed + laser->end_offset;
    if (laser->end_offset - laser->start_offset > laser->max_length) {
        laser->start_offset = laser->end_offset - laser->max_length;
    }
    if (laser->start_offset < 0.0f) {
        laser->start_offset = 0.0f;
    }
    const float length = laser->end_offset - laser->start_offset;
    VEC3 size = { .x = length, .y = laser->width / 2.0f };
    const VEC3 center = {
        .x = length / 2.0f + laser->start_offset + laser->pos.x,
        .y = laser->pos.y,
    };
    const ANM_SPRITE *const sprite = laser->beam.sprite_data;
    if (sprite != nullptr) {
        laser->beam.scale_x = laser->width / sprite->width;
        laser->beam.scale_y = length / sprite->height;
    }
    laser->beam.rotation.z = Angle_AddNormalize(laser->angle, MATH_HALF_PI);
    laser->beam.rotation_changed = true;
    switch (laser->state) {
    case LASER_STARTING:
        if ((laser->flags & LASER_FLAG_FADE) != 0) {
            M_FadeLaser(laser);
        } else {
            const int32_t grow_frames =
                laser->start_frames > M_LASER_GROW_FRAMES //
                ? M_LASER_GROW_FRAMES
                : laser->start_frames;
            const float width =
                laser->start_frames - grow_frames < laser->timer.current
                ? Timer_GetFloat(&laser->timer) * laser->width
                    / (float)laser->start_frames
                : 1.2f;
            laser->base_width = width;
            laser->beam.scale_x = width / 16.0f;
            size.x = width / 2.0f;
        }
        if (laser->timer.current >= laser->hit_start_frame) {
            Player_AddThreatTurned(
                side, center, size, laser->pos, laser->angle);
        }
        if (laser->timer.current < laser->start_frames) {
            break;
        }
        Timer_Set(&laser->timer, 0);
        laser->state = LASER_FIRING;
        laser->base_width = laser->width;
        // Hands the player the beam a second time in the frame that starts
        // firing.
        [[fallthrough]];
    case LASER_FIRING:
        Player_AddThreatTurned(side, center, size, laser->pos, laser->angle);
        if (laser->timer.current < laser->duration_frames) {
            break;
        }
        Timer_Set(&laser->timer, 0);
        laser->state = LASER_ENDING;
        if (laser->end_frames == 0) {
            laser->active = false;
            return false;
        }
        [[fallthrough]];
    case LASER_ENDING:
        if ((laser->flags & LASER_FLAG_FADE) != 0) {
            M_FadeLaser(laser);
        } else if (laser->end_frames > 0) {
            const float width = laser->width
                - Timer_GetFloat(&laser->timer) * laser->width
                    / (float)laser->end_frames;
            laser->beam.scale_x = width / 16.0f;
            size.x = width / 2.0f;
        }
        if (laser->timer.current < laser->end_hit_frames) {
            Player_AddThreatTurned(
                side, center, size, laser->pos, laser->angle);
        }
        if (laser->timer.current < laser->end_frames) {
            break;
        }
        laser->active = false;
        return false;
    }
    if (laser->start_offset >= M_LASER_MAX_START) {
        laser->active = false;
    }
    return true;
}

static void M_AddDrawn(BULLET_POOL *const pool, BULLET *const bullet)
{
    BULLET **const list = &pool->draw_lists[bullet->sprites.size_class];
    bullet->next_drawn = *list;
    *list = bullet;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    const M_ELEMS *const elems = arg;
    const SIDE_ID side = elems->side;
    BULLET_POOL *const pool = M_Get(side);
    // pause: nothing runs while the match holds.
    if (Session_IsHeld()) {
        return CHAIN_CONTINUE;
    }
    Playfield_SetCamera(side);
    const bool frozen = g_Session->match.frozen[side];
    pool->count = 0;
    pool->counts[BULLET_SET_ATTACK] = 0;
    pool->counts[BULLET_SET_SCRIPT] = 0;
    for (int32_t i = 0; i < BULLET_SIZE_CLASS_COUNT; i++) {
        pool->draw_lists[i] = nullptr;
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &pool->bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (frozen) {
            M_AddDrawn(pool, bullet);
            continue;
        }
        pool->count++;
        pool->counts[i < BULLET_ATTACK_COUNT ? 0 : 1]++;
        if (!M_UpdateBullet(side, bullet)) {
            M_Free(bullet);
            continue;
        }
        Timer_TickAt(&bullet->timer, GameTime_GetSpeed());
        M_AddDrawn(pool, bullet);
    }
    if (frozen) {
        return CHAIN_CONTINUE;
    }
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &pool->lasers[i];
        if (!laser->active || !M_UpdateLaser(side, laser)) {
            continue;
        }
        Timer_TickAt(&laser->timer, GameTime_GetSpeed());
        Anm_Step(&laser->beam);
    }
    return CHAIN_CONTINUE;
}

// Draws the glow at the start of laser, with sine and cosine of its angle.
static void M_DrawOrigin(
    const SIDE_ID side, LASER *const laser, const float sine,
    const float cosine, const ANM_DRAW *const draw)
{
    ANM_VM *const origin = &laser->origin;
    const VEC3 at = {
        cosine * laser->start_offset + laser->pos.x,
        sine * laser->start_offset + laser->pos.y,
        0.0f,
    };
    origin->pos = Playfield_ToScreen(side, at);
    origin->pos.z = 0.05f;
    origin->color = (laser->beam.color & 0xffffffu) | 0xff000000u;
    origin->scale_x =
        laser->width / 10.0f * ((16.0f - laser->start_offset) / 16.0f);
    origin->scale_y = origin->scale_x;
    if (origin->scale_y <= 0.0f) {
        origin->scale_x = laser->width / 10.0f;
        origin->scale_y = origin->scale_x;
    }
    Anm_Draw(origin, draw);
}

static void M_DrawLaser(
    const SIDE_ID side, LASER *const laser, const ANM_DRAW *const draw)
{
    float sine;
    float cosine;
    X87_SinCos(laser->angle, &sine, &cosine);
    const float length =
        (laser->end_offset - laser->start_offset) / 2.0f + laser->start_offset;
    const VEC3 at = {
        cosine * length + laser->pos.x,
        sine * length + laser->pos.y,
        0.0f,
    };
    laser->beam.pos = Playfield_ToScreen(side, at);
    laser->beam.pos.z = 0.07f;
    Anm_Draw(&laser->beam, draw);
    if ((laser->start_offset < 16.0f || laser->speed == 0.0f)
        && (!laser->hide_origin_while_starting
            || laser->state != LASER_STARTING)) {
        M_DrawOrigin(side, laser, sine, cosine, draw);
    }
}

static void M_DrawBullet(
    const SIDE_ID side, BULLET *const bullet, const ANM_DRAW *const draw)
{
    ANM_VM *vm = &bullet->sprites.flying;
    if (bullet->state >= BULLET_SPAWNING_1
        && bullet->state <= BULLET_SPAWNING_3) {
        vm = &bullet->sprites.spawning[bullet->state - BULLET_SPAWNING_1];
    } else if (bullet->state == BULLET_FADING) {
        vm = &bullet->sprites.fading;
    }
    vm->pos = Playfield_ToScreen(side, bullet->pos);
    vm->pos.z = 0.05f;
    vm->color = (vm->color & 0xff000000u) | 0xffffffu;
    if (vm->auto_rotate != 0) {
        vm->rotation.z = Angle_AddNormalize(bullet->angle, MATH_HALF_PI);
        vm->rotation_changed = true;
    }
    Anm_Draw(vm, draw);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const M_ELEMS *const elems = arg;
    const SIDE_ID side = elems->side;
    BULLET_POOL *const pool = M_Get(side);
    const ANM_DRAW draw = Playfield_GetDraw(side);
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &pool->lasers[i];
        if (laser->active) {
            M_DrawLaser(side, laser, &draw);
        }
    }
    for (int32_t i = 0; i < BULLET_SIZE_CLASS_COUNT; i++) {
        for (BULLET *bullet = pool->draw_lists[i]; bullet != nullptr;
             bullet = bullet->next_drawn) {
            M_DrawBullet(side, bullet, &draw);
        }
    }
    // effect_pool: draw side's effects of the second list, which draw with
    // the bullets.
    return CHAIN_CONTINUE;
}

static void M_SetHitbox(BULLET_SPRITES *const type, const int32_t script)
{
    const float height = type->flying.sprite_data->height;
    float size;
    if (height <= 8.0f) {
        size = 4.0f;
        type->size_class = 5;
    } else if (height <= 16.0f) {
        switch (script) {
        case 2:
        case 4:
        case 5:
        case 6:
        case 0x60:
        case 0x61:
        case 0x62:
        case 0x65:
        case 0x66:
        case 0x6a:
            size = 4.0f;
            type->size_class = 4;
            break;
        default:
            size = 6.0f;
            type->size_class = 3;
            break;
        }
    } else if (height <= 32.0f) {
        switch (script) {
        case 8:
        case 0x67:
        case 0x68:
        case 0x69:
        case 0x6b:
            size = 5.0f;
            type->size_class = 2;
            break;
        case 9:
        case 0x63:
        case 0x64:
            size = 8.0f;
            type->size_class = 1;
            break;
        default:
            size = 10.0f;
            type->size_class = 1;
            break;
        }
    } else {
        size = 24.0f;
        type->size_class = 0;
    }
    type->hitbox_size.x = size;
    type->hitbox_size.y = size;
}

static RESULT M_Added(void *const arg)
{
    const M_ELEMS *const elems = arg;
    BULLET_POOL *const pool = M_Get(elems->side);
    if (Anm_GetSpriteEntry(EFFECT_FIRST_SCRIPT)->slot != ANM_SLOT_BULLET) {
        MUST(Anm_Load(ANM_SLOT_BULLET, "etama.anm", EFFECT_FIRST_SCRIPT));
    }
    for (int32_t i = 0; i < M_SET_UP_TYPE_COUNT; i++) {
        BULLET_SPRITES *const type = &pool->types[i];
        const int32_t *const scripts = m_TypeScripts[i];
        const int32_t flying = EFFECT_FIRST_SCRIPT + scripts[M_SCRIPT_FLYING];
        Anm_StartScript(&type->flying, flying);
        for (int32_t j = 0; j < BULLET_SPAWN_SPRITE_COUNT; j++) {
            const int32_t script = scripts[M_SCRIPT_SPAWNING + j];
            Anm_StartScript(&type->spawning[j], EFFECT_FIRST_SCRIPT + script);
        }
        const int32_t fading = EFFECT_FIRST_SCRIPT + scripts[M_SCRIPT_FADING];
        Anm_StartScript(&type->fading, fading);
        type->flying.z_write_off = true;
        for (int32_t j = 0; j < BULLET_SPAWN_SPRITE_COUNT; j++) {
            type->spawning[j].z_write_off = true;
        }
        type->fading.z_write_off = true;
        FAIL_IF(
            type->flying.sprite_data == nullptr,
            "bullet script %d shows no sprite", flying);
        type->first_sprite = type->flying.sprite;
        type->flying.base_sprite = type->flying.sprite;
        M_SetHitbox(type, scripts[M_SCRIPT_FLYING]);
    }
    return OK;
}

// Fades the bullet of side whose threat killed the player.
static void M_Struck(void *const arg, void *const data)
{
    const M_ELEMS *const elems = arg;
    BULLET_POOL *const pool = M_Get(elems->side);
    BULLET *const bullet = data;
    if (bullet >= pool->bullets && bullet < pool->bullets + BULLET_COUNT) {
        bullet->state = BULLET_FADING;
    }
}

RESULT BulletPool_Register(const SIDE_ID side)
{
    BULLET_POOL *const pool = M_Get(side);
    M_ELEMS *const elems = &m_Elems[side];
    memset(pool, 0, sizeof(*pool));
    elems->side = side;
    Chain_InitElem(&elems->calc, M_Calc, elems);
    elems->calc.added = M_Added;
    MUST(Chain_AddCalc(&elems->calc, (int16_t)(M_CALC_PRIORITY + side)));
    MUST(Hook_Subscribe(PLAYER_EVENT_STRUCK, M_Struck, elems));
    Chain_InitElem(&elems->draw, M_Draw, elems);
    return Chain_AddDraw(&elems->draw, (int16_t)(M_DRAW_PRIORITY + side));
}

void BulletPool_Remove(const SIDE_ID side)
{
    M_ELEMS *const elems = &m_Elems[side];
    Chain_Remove(&elems->calc);
    Chain_Remove(&elems->draw);
    Hook_Unsubscribe(PLAYER_EVENT_STRUCK, M_Struck, elems);
    memset(M_Get(side), 0, sizeof(m_Pools[side]));
}

void BulletPool_Reset(const SIDE_ID side)
{
    BULLET_POOL *const pool = M_Get(side);
    memset(pool->bullets, 0, sizeof(pool->bullets));
    memset(pool->lasers, 0, sizeof(pool->lasers));
}

BULLET *BulletPool_FirePattern(
    const SIDE_ID side, const BULLET_SET set,
    const BULLET_SHOOTER *const shooter)
{
    BULLET_POOL *const pool = M_Get(side);
    ASSERT(shooter->type >= 0 && shooter->type < BULLET_TYPE_COUNT);
    const BULLET_SPRITES *const type = &pool->types[shooter->type];
    const float aim_angle = Player_GetAngleFrom(side, shooter->pos);
    BULLET *last = nullptr;
    for (int32_t row = 0; row < shooter->rows; row++) {
        for (int32_t col = 0; col < shooter->columns; col++) {
            BULLET *const bullet = M_FindFree(pool, set);
            if (bullet == nullptr) {
                last = &pool->bullets[m_SetFirst[set]];
                continue;
            }
            M_Spawn(bullet, shooter, type, col, row, aim_angle);
            last = bullet;
        }
    }
    if ((shooter->flags & BULLET_FLAG_SOUND) != 0) {
        Sound_PlayEffectAt(shooter->sound, shooter->pos.x);
    }
    return last;
}

LASER *BulletPool_SpawnLaser(
    const SIDE_ID side, const BULLET_SHOOTER *const shooter)
{
    BULLET_POOL *const pool = M_Get(side);
    ASSERT(
        shooter->color >= 0
        && shooter->color < (int32_t)ARRAY_SIZE(m_ColorOffsets16));
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &pool->lasers[i];
        if (laser->active) {
            continue;
        }
        Anm_StartScript(&laser->beam, shooter->type + M_FIRST_LASER_SCRIPT);
        Anm_SetSprite(&laser->beam, laser->beam.sprite + shooter->color);
        Anm_ResetVm(&laser->origin);
        Anm_SetSprite(
            &laser->origin,
            M_LASER_ORIGIN_SPRITE + m_ColorOffsets16[shooter->color]);
        laser->origin.blend_mode = ANM_BLEND_ADD;
        laser->pos = shooter->pos;
        laser->active = true;
        laser->angle = shooter->angle1;
        if (shooter->aim == BULLET_AIM_FAN_AT_PLAYER) {
            laser->angle += Player_GetAngleFrom(side, shooter->pos);
        }
        laser->flags = (uint16_t)shooter->flags;
        Timer_Set(&laser->timer, 0);
        laser->start_offset = shooter->laser.start_offset;
        laser->end_offset = shooter->laser.end_offset;
        laser->max_length = shooter->laser.max_length;
        laser->width = shooter->laser.width;
        laser->speed = shooter->speed1;
        laser->start_frames = shooter->laser.start_frames;
        laser->duration_frames = shooter->laser.firing_frames;
        laser->end_frames = shooter->laser.end_frames;
        laser->hit_start_frame = shooter->laser.hit_start_frame;
        laser->end_hit_frames = shooter->laser.end_hit_frames;
        laser->hide_origin_while_starting = false;
        laser->state = laser->start_frames == 0 ? LASER_FIRING : LASER_STARTING;
        return laser;
    }
    return &m_SpareLaser;
}

void BulletPool_ResetShooter(BULLET_SHOOTER *const shooter)
{
    memset(shooter, 0, sizeof(*shooter));
    shooter->bullet_sound = -1;
}

void BulletPool_SetShooterCommand(
    BULLET_SHOOTER *const shooter, const int32_t index,
    const BULLET_COMMAND command)
{
    ASSERT(index >= 0 && index < BULLET_COMMAND_COUNT);
    shooter->commands[index] = command;
    shooter->flags |= (int32_t)command.flag;
}

void BulletPool_DoubleNear(
    const SIDE_ID side, const VEC3 pos, const float radius, const int16_t type,
    const float speeds[BULLET_SET_COUNT])
{
    BULLET_POOL *const pool = M_Get(side);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &pool->bullets[i];
        if (bullet->state == BULLET_FREE || bullet->doubled
            || bullet->sprites.first_sprite == EFFECT_FIRST_SCRIPT + 0x14a) {
            continue;
        }
        const float x = bullet->pos.x - pos.x;
        const float y = bullet->pos.y - pos.y;
        if (x * x + y * y > radius * radius) {
            continue;
        }
        const BULLET_SET set =
            i < BULLET_ATTACK_COUNT ? BULLET_SET_ATTACK : BULLET_SET_SCRIPT;
        bullet->doubled = true;
        BULLET_SHOOTER shooter;
        BulletPool_ResetShooter(&shooter);
        shooter.pos = bullet->pos;
        shooter.type = type;
        shooter.aim = BULLET_AIM_FAN;
        shooter.columns = 1;
        shooter.rows = 1;
        shooter.angle1 = bullet->angle;
        shooter.speed1 = bullet->speed + speeds[set];
        BulletPool_FirePattern(side, set, &shooter)->doubled = true;
    }
}

// Stops bullet and turns it to a random angle, with no commands left.
static void M_Stop(BULLET *const bullet)
{
    bullet->speed = 0.0f;
    bullet->angle = Random_F32SignedInRange(MATH_PI);
    bullet->velocity = (VEC3) { 0.0f, 0.0f, 0.0f };
    bullet->next_command = 0;
    bullet->flags = 0;
    bullet->running = 0;
    for (int32_t i = 0; i < BULLET_COMMAND_COUNT; i++) {
        bullet->commands[i].flag = 0;
    }
}

// Sets command index of bullet and adds its flag to the flags.
static void M_SetCommand(
    BULLET *const bullet, const int32_t index, const BULLET_COMMAND command)
{
    bullet->commands[index] = command;
    bullet->flags |= command.flag;
}

// Gives bullet the commands, from index on, that hold it and then speed
// it up by speed along its angle.
static void M_HoldThenAccelerate(
    BULLET *const bullet, const int32_t index, const float speed)
{
    const BULLET_COMMAND hold = {
        .flag = BULLET_FLAG_WAIT,
        .frames = M_SCATTER_FRAMES,
    };
    const BULLET_COMMAND accelerate = {
        .flag = BULLET_FLAG_ACCELERATE,
        .frames = M_SCATTER_FRAMES,
        .args = { speed, -999.0f },
    };
    M_SetCommand(bullet, index, hold);
    M_SetCommand(bullet, index + 1, accelerate);
}

// Recolors bullet if it is small and recolor is set, then stops it.
static void M_Scatter(BULLET *const bullet, const bool recolor)
{
    const ANM_VM *const flying = &bullet->sprites.flying;
    if (recolor && flying->sprite_height <= M_SCATTER_SMALL_HEIGHT) {
        Anm_SetSprite(
            &bullet->sprites.flying,
            bullet->sprites.first_sprite + M_SCATTER_COLOR);
    }
    M_Stop(bullet);
}

void BulletPool_Scatter(const SIDE_ID side, const float speed)
{
    BULLET_POOL *const own = M_Get(side);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &own->bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        M_Scatter(bullet, true);
        M_HoldThenAccelerate(bullet, 0, speed);
    }
    BULLET_POOL *const other = M_Get(side == SIDE_P1 ? SIDE_P2 : SIDE_P1);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &other->bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        const int32_t first = bullet->sprites.first_sprite;
        M_Scatter(bullet, first < M_SCATTER_UNCOLORED_SPRITE);
        // The original counts the spare bullet after the attack set.
        const int32_t slot = i < BULLET_ATTACK_COUNT ? i : i + 1;
        const float height = bullet->sprites.flying.sprite_height;
        if (slot % 2 == 0 && height == M_SCATTER_SMALL_HEIGHT) {
            const BULLET_COMMAND change = {
                .flag = BULLET_FLAG_CHANGE_TYPE,
                .frames = 0,
                .count = M_SCATTER_COLOR,
            };
            bullet->type = 0;
            M_SetCommand(bullet, 0, change);
            M_HoldThenAccelerate(bullet, 1, speed);
        } else {
            M_HoldThenAccelerate(bullet, 0, speed);
        }
    }
}
