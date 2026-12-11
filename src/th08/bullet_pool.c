#include "th08/bullet_pool.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/sound.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 14
#define M_DRAW_PRIORITY 13
#define M_ANM_SLOT 6
#define M_SET_UP_TYPE_COUNT 21
#define M_OUT_OF_BOUNDS_FRAMES 0x80
#define M_START_FAST_FRAMES 16
#define M_GRAZE_FRAMES 16
#define M_CLEAR_FRAMES 10
#define M_FIRST_BONUS 2000
#define M_BONUS_STEP 20
#define M_LASER_ITEM_SPACING 32.0f
#define M_FIRST_LASER_SCRIPT (EFFECT_FIRST_SCRIPT + 10)
#define M_LASER_ORIGIN_SPRITE (EFFECT_FIRST_SCRIPT + 0x92)
#define M_LASER_GROW_FRAMES 30
#define M_LASER_GRAZE_INTERVAL 20
#define M_LASER_MAX_START 640.0f
#define M_PLAY_WIDTH 384.0f
#define M_PLAY_HEIGHT 448.0f
#define M_MARKED_SPRITE_OFFSET 0x10
#define M_SLOW_FIRST_SPRITE (EFFECT_FIRST_SCRIPT + 0x60)
#define M_SLOW_SPRITE (EFFECT_FIRST_SCRIPT + 0x6f)
#define M_FADE_IN_FRAMES 15
#define M_FREEZE_COLOR COLOR_ARGB(0xff, 0xf0, 0x10, 0x10)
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

// Hold the scripts of each type, from etama.anm's first.
static const int32_t m_TypeScripts[M_SET_UP_TYPE_COUNT][M_SCRIPT_COUNT] = {
    { 0, 18, 19, 20, 15 },   { 1, 21, 22, 23, 16 },   { 2, 21, 22, 23, 16 },
    { 3, 21, 22, 23, 16 },   { 4, 21, 22, 23, 16 },   { 5, 21, 22, 23, 16 },
    { 6, 21, 22, 23, 16 },   { 7, 24, 24, 24, 17 },   { 8, 24, 24, 24, 17 },
    { 9, 24, 24, 24, 17 },   { 25, 27, 27, 27, 26 },  { 106, 21, 22, 23, 16 },
    { 107, 21, 22, 23, 16 }, { 108, 21, 22, 23, 16 }, { 109, 24, 24, 24, 17 },
    { 110, 24, 24, 24, 17 }, { 111, 21, 22, 23, 16 }, { 112, 21, 22, 23, 16 },
    { 113, 24, 24, 24, 17 }, { 114, 24, 24, 24, 17 }, { 115, 24, 24, 24, 17 },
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

static BULLET_POOL m_Bullets;
const BULLET_POOL *const g_BulletPool = &m_Bullets;

static LASER m_SpareLaser;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

// Returns v / f as D3DX does: multiplied by the reciprocal of f.
static VEC3 M_Div(const VEC3 v, const float f)
{
    return Vec3_Scale(v, 1.0f / f);
}

static void M_SetVelocity(VEC3 *const v, const float angle, const float speed)
{
    X87_SinCosScale(angle, speed, &v->x, &v->y);
}

static bool M_KeepsSprites(void)
{
    return g_Session->run.stage_cleared;
}

static bool M_IsRunning(const ANM_VM *const vm)
{
    return vm->script != nullptr && vm->pc >= 0;
}

static void M_Free(BULLET *const bullet)
{
    bullet->state = BULLET_FREE;
    Timer_Set(&bullet->timer, 0);
    Timer_Set(&bullet->graze_timer, 0);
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

// Drops item at pos, homing. Takes the item as it is, so that -1 and
// ITEM_TWO_TIME_ORBS drop items that do nothing.
static void M_Drop(const VEC3 pos, const int32_t item)
{
    ItemPool_Spawn(pos, (ITEM_TYPE)item, ITEM_HOMING);
}

// Drops the item of the hit area that bullet touched, homing: two time
// orbs for ITEM_TWO_TIME_ORBS, nothing for -1.
static void M_DropAreaItem(const BULLET *const bullet)
{
    const int32_t item = g_Player->clear_item;
    if (item == ITEM_TWO_TIME_ORBS) {
        M_Drop(bullet->pos, ITEM_TIME_ORB);
        M_Drop(bullet->pos, ITEM_TIME_ORB);
    } else if (item >= 0) {
        M_Drop(bullet->pos, item);
    }
}

static bool M_TouchesArea(const BULLET *const bullet)
{
    return Player_CheckHitAreas(bullet->pos, bullet->sprites.hitbox_size)
        == PLAYER_CONTACT_CLEARED;
}

static BULLET *M_FindFree(void)
{
    int32_t index = m_Bullets.next_bullet;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (m_Bullets.bullets[index].state == BULLET_FREE) {
            return &m_Bullets.bullets[index];
        }
        index = (index + 1) % BULLET_COUNT;
    }
    return nullptr;
}

// Returns the angle of the bullet at column col and row row, and sets
// *speed to its speed.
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
            angle +=
                (float)(col / 2) * shooter->angle2 + shooter->angle2 * 0.5f;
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
        angle += (float)row * shooter->angle2 + shooter->angle1;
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
        angle = Random_F32() * (shooter->angle1 - shooter->angle2)
            + shooter->angle2;
        break;
    case BULLET_AIM_RING_RANDOM_SPEED:
        *speed = Random_F32() * (shooter->speed1 - shooter->speed2)
            + shooter->speed2;
        angle += (float)col * MATH_TWO_PI / (float)shooter->columns;
        angle += (float)row * shooter->angle2 + shooter->angle1;
        break;
    case BULLET_AIM_RANDOM:
        angle = Random_F32() * (shooter->angle1 - shooter->angle2)
            + shooter->angle2;
        *speed = Random_F32() * (shooter->speed1 - shooter->speed2)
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
    bullet->sprites = m_Bullets.types[type];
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
    BulletPool_FirePattern(&shooter);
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

// Returns whether a bullet was free for it.
static bool M_Spawn(
    const BULLET_SHOOTER *const shooter, const BULLET_SPRITES *const type,
    const int32_t col, const int32_t row, const float aim_angle)
{
    BULLET *const bullet = M_FindFree();
    if (bullet == nullptr) {
        return false;
    }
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
    Timer_Set(&bullet->graze_timer, 0);
    bullet->speed = speed;
    bullet->angle = Angle_AddNormalize(angle, 0.0f);
    bullet->pos = shooter->pos;
    bullet->pos.z = 0.1f;
    // Takes the angle before it is normalized.
    M_SetVelocity(&bullet->velocity, angle, speed * GameTime_GetSpeed());
    bullet->color = shooter->color;
    bullet->pattern_state = 0;
    bullet->spawned_in_area = false;
    M_CopySprite(&bullet->sprites.flying, &type->flying);
    M_CopySprite(&bullet->sprites.fading, &type->fading);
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
    // Fades only after the commands ran.
    if (m_Bullets.clear_frames != 0
        && (bullet->flags & BULLET_FLAG_RESIST_CLEAR) == 0) {
        bullet->state = BULLET_FADING;
    }
    m_Bullets.next_bullet =
        (int32_t)(bullet - m_Bullets.bullets + 1) % BULLET_COUNT;
    return true;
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
        default:
            bullet->angle = Angle_AddNormalize(
                Player_GetAngleFrom(bullet->pos), bullet->turn.angle);
            break;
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
        &bullet->velocity, bullet->angle, speed * GameTime_GetSpeed());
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
    if (bullet->pos.x < 0.0f || bullet->pos.x >= M_PLAY_WIDTH) {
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
        bullet->pos.x += M_PLAY_WIDTH;
    } else if (bullet->pos.x > M_PLAY_WIDTH) {
        bullet->pos.x -= M_PLAY_WIDTH;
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

static void M_Clear(BULLET *const bullet)
{
    bullet->state = BULLET_FADING;
    M_DropAreaItem(bullet);
}

static void M_TestPlayer(BULLET *const bullet)
{
    const bool resists = (bullet->flags & BULLET_FLAG_RESIST_CLEAR) != 0;
    if (!bullet->grazed && bullet->graze_timer.current >= M_GRAZE_FRAMES) {
        const PLAYER_CONTACT graze =
            Player_CheckGraze(bullet->pos, bullet->sprites.hitbox_size);
        if (graze == PLAYER_CONTACT_CLEARED && !resists) {
            M_Clear(bullet);
        }
        if (graze != PLAYER_CONTACT_BOX) {
            return;
        }
        bullet->grazed = true;
    }
    const PLAYER_CONTACT hit =
        Player_CheckHit(bullet->pos, bullet->sprites.hitbox_size);
    if (hit == PLAYER_CONTACT_BOX) {
        bullet->state = BULLET_FADING;
    } else if (hit == PLAYER_CONTACT_CLEARED && !resists) {
        M_Clear(bullet);
    }
}

// Moves a flying bullet. Returns false when it left the play area for
// good, which frees it.
static bool M_Fly(BULLET *const bullet)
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
        M_TestPlayer(bullet);
    }
    if (M_IsRunning(&bullet->sprites.flying)) {
        Anm_Step(&bullet->sprites.flying);
    }
    return true;
}

// Runs bullet for this frame. Returns false when it is freed.
static bool M_UpdateBullet(BULLET *const bullet)
{
    switch (bullet->state) {
    case BULLET_SPAWNING_1:
    case BULLET_SPAWNING_2:
    case BULLET_SPAWNING_3: {
        const int32_t i = bullet->state - BULLET_SPAWNING_1;
        Timer_SubAt(&bullet->graze_timer, 1, GameTime_GetSpeed());
        bullet->pos =
            Vec3_Add(bullet->pos, M_Div(bullet->velocity, m_SpawnDivisors[i]));
        if ((bullet->flags & BULLET_FLAG_RESIST_CLEAR) == 0
            && M_TouchesArea(bullet)) {
            bullet->spawned_in_area = true;
        }
        if (!Anm_Step(&bullet->sprites.spawning[i])) {
            return true;
        }
        if (bullet->spawned_in_area) {
            // Drops the item, but flies on: the flight starts over the fade.
            M_DropAreaItem(bullet);
        }
        bullet->state = BULLET_FLYING;
        Timer_Set(&bullet->timer, 0);
        return M_Fly(bullet);
    }
    case BULLET_FLYING:
        return M_Fly(bullet);
    case BULLET_FADING:
        bullet->pos = Vec3_Add(bullet->pos, M_Div(bullet->velocity, 2.0f));
        return !Anm_Step(&bullet->sprites.fading);
    default:
        return true;
    }
}

// Tests laser against the player: the box of size centered on pos, in the
// frame of the laser.
static void M_HitLaser(
    const LASER *const laser, const VEC3 pos, const VEC3 size,
    const bool can_graze)
{
    Player_CheckLaserHit(pos, size, laser->pos, laser->angle, can_graze);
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

// Runs laser for this frame. Returns false when it ended, which skips the
// rest of its frame.
static bool M_UpdateLaser(LASER *const laser)
{
    laser->end_offset = GameTime_GetSpeed() * laser->speed + laser->end_offset;
    if (laser->end_offset - laser->start_offset > laser->max_length) {
        laser->start_offset = laser->end_offset - laser->max_length;
    }
    if (laser->start_offset < 0.0f) {
        laser->start_offset = 0.0f;
    }
    // Shortens the hit box of a laser whose start has left its origin.
    const float length = laser->end_offset - laser->start_offset;
    VEC3 size = {
        .x = laser->start_offset <= 0.0f ? length : length * 0.7f,
        .y = laser->width / 2.0f,
    };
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
            laser->shown_width = width;
            laser->beam.scale_x = width / 16.0f;
            size.x = width / 2.0f;
        }
        if (laser->timer.current >= laser->hit_start_frame) {
            M_HitLaser(laser, center, size, false);
        }
        if (laser->timer.current < laser->start_frames) {
            break;
        }
        Timer_Set(&laser->timer, 0);
        laser->state = LASER_FIRING;
        laser->shown_width = laser->width;
        // Tests the player a second time in the frame that starts firing.
        [[fallthrough]];
    case LASER_FIRING: {
        const bool graze = laser->timer.current % M_LASER_GRAZE_INTERVAL == 0;
        M_HitLaser(laser, center, size, graze);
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
    }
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
            M_HitLaser(laser, center, size, false);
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

static void M_Update(void)
{
    m_Bullets.count = 0;
    for (int32_t i = 0; i < BULLET_SIZE_CLASS_COUNT; i++) {
        m_Bullets.draw_lists[i] = nullptr;
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet =
            &m_Bullets.bullets[i == 0 ? 0 : BULLET_COUNT - i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        m_Bullets.count++;
        if (!M_UpdateBullet(bullet)) {
            M_Free(bullet);
            continue;
        }
        Timer_TickAt(&bullet->timer, GameTime_GetSpeed());
        Timer_TickAt(&bullet->graze_timer, GameTime_GetSpeed());
        BULLET **const list = &m_Bullets.draw_lists[bullet->sprites.size_class];
        bullet->next_drawn = *list;
        *list = bullet;
    }
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Bullets.lasers[i];
        if (!laser->active || !M_UpdateLaser(laser)) {
            continue;
        }
        Timer_TickAt(&laser->timer, GameTime_GetSpeed());
        Anm_Step(&laser->beam);
    }
    if (m_Bullets.clear_frames != 0) {
        m_Bullets.clear_frames--;
    }
}

// Drops a star at the position of laser with at_origin, and every 32
// pixels along it.
static void M_DropAlongLaser(const LASER *const laser, const bool at_origin)
{
    if (at_origin) {
        M_Drop(laser->pos, ITEM_STAR);
    }
    float s;
    float c;
    X87_SinCos(laser->angle, &s, &c);
    for (float t = laser->start_offset; laser->end_offset > t;
         t += M_LASER_ITEM_SPACING) {
        const VEC3 pos = {
            c * t + laser->pos.x,
            s * t + laser->pos.y,
            0.0f,
        };
        M_Drop(pos, ITEM_STAR);
    }
}

static void M_EndLaser(LASER *const laser)
{
    laser->state = LASER_ENDING;
    Timer_Set(&laser->timer, 0);
    laser->width = laser->shown_width;
}

// Clears every bullet that is not fading: to stars with to_items, else
// fading. A bullet in a hit area turns into the item of the area either
// way. Ends every laser, but with to_items those with
// LASER_FLAG_RESIST_CLEAR, and drops stars along those that end.
static void M_ClearAll(const bool to_items)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->state == BULLET_FADING) {
            continue;
        }
        if (M_TouchesArea(bullet)) {
            M_Drop(bullet->pos, g_Player->clear_item);
            memset(bullet, 0, sizeof(*bullet));
        } else if (to_items) {
            M_Drop(bullet->pos, ITEM_STAR);
            memset(bullet, 0, sizeof(*bullet));
        } else {
            bullet->state = BULLET_FADING;
        }
    }
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Bullets.lasers[i];
        if (!laser->active
            || ((laser->flags & LASER_FLAG_RESIST_CLEAR) != 0 && to_items)) {
            continue;
        }
        if (laser->state < LASER_ENDING) {
            M_EndLaser(laser);
            if (to_items) {
                M_DropAlongLaser(laser, false);
            }
        }
        laser->end_hit_frames = 0;
    }
    m_Bullets.clear_frames = M_CLEAR_FRAMES;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    if (g_Session->fight.deathbomb_freeze) {
        return CHAIN_CONTINUE;
    }
    while (ItemPool_Update().clear_bullets) {
        M_ClearAll(true);
    }
    M_Update();
    return CHAIN_CONTINUE;
}

// Draws the glow at the start of laser, with sine and cosine of its angle.
static void M_DrawOrigin(
    LASER *const laser, const float sine, const float cosine,
    const ANM_DRAW *const draw)
{
    ANM_VM *const origin = &laser->origin;
    origin->pos = (VEC3) {
        g_Playfield->area.x + (cosine * laser->start_offset + laser->pos.x),
        g_Playfield->area.y + (sine * laser->start_offset + laser->pos.y),
        0.05f,
    };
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

static void M_DrawLaser(LASER *const laser, const ANM_DRAW *const draw)
{
    float sine;
    float cosine;
    X87_SinCos(laser->angle, &sine, &cosine);
    const float length =
        (laser->end_offset - laser->start_offset) / 2.0f + laser->start_offset;
    laser->beam.pos = (VEC3) {
        g_Playfield->area.x + (cosine * length + laser->pos.x),
        g_Playfield->area.y + (sine * length + laser->pos.y),
        0.06f,
    };
    Anm_Draw(&laser->beam, draw);
    if ((laser->start_offset < 16.0f || laser->speed == 0.0f)
        && (!laser->hide_origin_while_starting
            || laser->state != LASER_STARTING)) {
        M_DrawOrigin(laser, sine, cosine, draw);
    }
}

static void M_DrawBullet(BULLET *const bullet, const ANM_DRAW *const draw)
{
    ANM_VM *vm = &bullet->sprites.flying;
    if (bullet->state >= BULLET_SPAWNING_1
        && bullet->state <= BULLET_SPAWNING_3) {
        vm = &bullet->sprites.spawning[bullet->state - BULLET_SPAWNING_1];
    } else if (bullet->state == BULLET_FADING) {
        vm = &bullet->sprites.fading;
    }
    vm->pos = (VEC3) {
        g_Playfield->area.x + bullet->pos.x,
        g_Playfield->area.y + bullet->pos.y,
        0.05f,
    };
    vm->color = (vm->color & 0xff000000u) | 0xffffffu;
    if (vm->auto_rotate != 0) {
        vm->rotation.z = Angle_AddNormalize(bullet->angle, MATH_HALF_PI);
        vm->rotation_changed = true;
    }
    Anm_Draw(vm, draw);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    const bool frozen = g_Session->fight.deathbomb_freeze;
    if (frozen) {
        Anm_SetColorModulation(M_FREEZE_COLOR);
    }
    ItemPool_Draw();
    const ANM_DRAW draw = Playfield_GetDraw();
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Bullets.lasers[i];
        if (laser->active) {
            M_DrawLaser(laser, &draw);
        }
    }
    for (int32_t i = 0; i < BULLET_SIZE_CLASS_COUNT; i++) {
        for (BULLET *bullet = m_Bullets.draw_lists[i]; bullet != nullptr;
             bullet = bullet->next_drawn) {
            M_DrawBullet(bullet, &draw);
        }
    }
    EffectPool_DrawNear();
    if (frozen) {
        Anm_ResetColorModulation();
    }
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
        case 0x6a:
        case 0x6b:
        case 0x6c:
        case 0x6f:
        case 0x70:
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
        case 0x71:
        case 0x72:
        case 0x73:
            size = 5.0f;
            type->size_class = 2;
            break;
        case 9:
        case 0x6d:
        case 0x6e:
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
    if (!M_KeepsSprites()) {
        MUST(Anm_Load(M_ANM_SLOT, "etama.anm", EFFECT_FIRST_SCRIPT));
    }
    for (int32_t i = 0; i < M_SET_UP_TYPE_COUNT; i++) {
        BULLET_SPRITES *const type = &m_Bullets.types[i];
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
        type->flying.base_sprite = type->flying.sprite;
        FAIL_IF(
            type->flying.sprite_data == nullptr,
            "bullet script %d shows no sprite", flying);
        M_SetHitbox(type, scripts[M_SCRIPT_FLYING]);
    }
    ItemPool_Reset();
    return OK;
}

static void M_Deleted(void *const arg)
{
    if (!M_KeepsSprites()) {
        Anm_Free(M_ANM_SLOT);
    }
}

RESULT BulletPool_Register(void)
{
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void BulletPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    memset(&m_Bullets, 0, sizeof(m_Bullets));
}

void BulletPool_FirePattern(const BULLET_SHOOTER *const shooter)
{
    if (m_Bullets.count >= BULLET_COUNT) {
        return;
    }
    ASSERT(shooter->type >= 0 && shooter->type < BULLET_TYPE_COUNT);
    const BULLET_SPRITES *const type = &m_Bullets.types[shooter->type];
    const float aim_angle = Player_GetAngleFrom(shooter->pos);
    bool spawning = true;
    for (int32_t row = 0; spawning && row < shooter->rows; row++) {
        for (int32_t col = 0; spawning && col < shooter->columns; col++) {
            spawning = M_Spawn(shooter, type, col, row, aim_angle);
        }
    }
    if ((shooter->flags & BULLET_FLAG_SOUND) != 0) {
        Sound_PlayEffectAt(shooter->sound, shooter->pos.x);
    }
}

LASER *BulletPool_SpawnLaser(const BULLET_SHOOTER *const shooter)
{
    if (m_Bullets.clear_frames != 0
        && (shooter->flags & LASER_FLAG_RESIST_CLEAR) == 0) {
        return &m_Bullets.lasers[0];
    }
    ASSERT(
        shooter->color >= 0
        && shooter->color < (int32_t)ARRAY_SIZE(m_ColorOffsets16));
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Bullets.lasers[i];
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
            laser->angle += Player_GetAngleFrom(shooter->pos);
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
        // Keeps shown_width from the slot's last laser.
        laser->hide_origin_while_starting = false;
        laser->state = laser->start_frames == 0 ? LASER_FIRING : LASER_STARTING;
        return laser;
    }
    return &m_SpareLaser;
}

void BulletPool_ClearAll(void)
{
    M_ClearAll(false);
}

void BulletPool_ClearAllToItems(void)
{
    M_ClearAll(true);
}

int32_t BulletPool_ClearAllWithBonus(
    const int32_t max_bonus, const bool to_items)
{
    int32_t sum = 0;
    int32_t score = M_FIRST_BONUS;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        const bool in_area = M_TouchesArea(bullet);
        M_Drop(bullet->pos, in_area ? g_Player->clear_item : ITEM_STAR);
        const uint32_t color = score >= max_bonus
            ? COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
            : COLOR_WHITE;
        Ascii_AddPopup(bullet->pos, score, color);
        sum += score;
        score += M_BONUS_STEP;
        if (score > max_bonus) {
            score = max_bonus;
        }
        bullet->state = BULLET_FADING;
    }
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Bullets.lasers[i];
        if (!laser->active) {
            continue;
        }
        if (laser->state < LASER_ENDING) {
            M_EndLaser(laser);
            if (to_items) {
                M_DropAlongLaser(laser, true);
            }
        }
        laser->end_hit_frames = 0;
    }
    m_Bullets.clear_frames = M_CLEAR_FRAMES;
    return sum;
}

void BulletPool_ClearCircleToItems(const VEC3 pos, const float radius)
{
    const float radius_sq = radius * radius;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->state == BULLET_FADING) {
            continue;
        }
        const VEC3 v = Vec3_Sub(bullet->pos, pos);
        if (Vec3_Dot(v, v) > radius_sq) {
            continue;
        }
        M_Drop(bullet->pos, ITEM_STAR);
        memset(bullet, 0, sizeof(*bullet));
    }
}

int32_t BulletPool_Count(void)
{
    return m_Bullets.count;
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

void Bullet_Free(const BULLET *const bullet)
{
    M_Free(&m_Bullets.bullets[bullet - m_Bullets.bullets]);
}

void Bullet_ClearFlags(const BULLET *const bullet, const uint32_t flags)
{
    m_Bullets.bullets[bullet - m_Bullets.bullets].flags &= ~flags;
}

// Returns 0 inside the inner square of zones, 1 inside the outer one with
// its left edge at outer_min_x, else 2.
static int32_t M_Zone(
    const BULLET_ZONES *const zones, const VEC3 pos, const float outer_min_x)
{
    if (pos.x > zones->inner_min.x && pos.x < zones->inner_max.x
        && pos.y > zones->inner_min.y && pos.y < zones->inner_max.y) {
        return 0;
    }
    if (pos.x > outer_min_x && pos.x < zones->outer_max.x
        && pos.y > zones->outer_min.y && pos.y < zones->outer_max.y) {
        return 1;
    }
    return 2;
}

void BulletPool_BounceAtZones(const BULLET_ZONES *const zones)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (bullet->pattern_state != 0) {
            bullet->pattern_state--;
            continue;
        }
        const VEC3 prev = Vec3_Sub(bullet->pos, bullet->velocity);
        const int32_t zone = M_Zone(zones, bullet->pos, zones->outer_min.x);
        const int32_t prev_zone = M_Zone(zones, prev, zones->prev_outer_min_x);
        if (zone == prev_zone) {
            continue;
        }
        bullet->pattern_state = 2;
        bullet->velocity = Vec3_Scale(bullet->velocity, -1.0f);
        const bool out = zone == 0 || prev_zone == 0;
        const float to = out ? zones->outer_half : zones->inner_half;
        const float from = out ? zones->inner_half : zones->outer_half;
        const VEC2 center = zones->center;
        bullet->pos.x = (bullet->pos.x - center.x) * to / from + center.x;
        bullet->pos.y = (bullet->pos.y - center.y) * to / from + center.y;
        bullet->angle = Angle_AddNormalize(bullet->angle, MATH_PI);
    }
}

// Turns bullet into its harmless sprite, added and unturned.
static void M_MakeHarmless(BULLET *const bullet)
{
    ANM_VM *const vm = &bullet->sprites.flying;
    vm->auto_rotate = 0;
    vm->blend_mode = ANM_BLEND_ADD;
    Anm_SetSprite(vm, vm->sprite + M_MARKED_SPRITE_OFFSET);
    bullet->harmless = true;
}

// Undoes M_MakeHarmless and sends bullet on at its own angle and speed.
static void M_MakeHarmful(BULLET *const bullet)
{
    ANM_VM *const vm = &bullet->sprites.flying;
    vm->auto_rotate = 1;
    vm->blend_mode = ANM_BLEND_ALPHA;
    Anm_SetSprite(vm, vm->sprite - M_MARKED_SPRITE_OFFSET);
    bullet->harmless = false;
    M_SetVelocity(
        &bullet->velocity, bullet->angle, GameTime_GetSpeed() * bullet->speed);
}

void BulletPool_ToggleMarked(
    const uint32_t mask, const float angle, const float speed)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE || (bullet->flags & mask) == 0) {
            continue;
        }
        if (bullet->sprites.flying.auto_rotate == 1) {
            M_MakeHarmless(bullet);
            M_SetVelocity(
                &bullet->velocity, angle, GameTime_GetSpeed() * speed);
        } else {
            M_MakeHarmful(bullet);
        }
    }
}

void BulletPool_CycleMarked(const uint32_t mask, const float speed)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE || (bullet->flags & mask) == 0) {
            continue;
        }
        ANM_VM *const vm = &bullet->sprites.flying;
        if (vm->auto_rotate == 1) {
            Anm_SetAlpha(vm, 0);
            M_MakeHarmless(bullet);
            M_SetVelocity(
                &bullet->velocity, bullet->angle, GameTime_GetSpeed() * speed);
        } else if (vm->auto_rotate == 0) {
            vm->auto_rotate = 2;
            Anm_SetAlpha(vm, 0);
            Anm_StartAlphaInterp(
                vm, M_FADE_IN_FRAMES, ANM_EASE_LINEAR, 0, 0xff);
        } else {
            M_MakeHarmful(bullet);
        }
    }
}

void BulletPool_SlowDown(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        bullet->velocity = Vec3_Scale(bullet->velocity, GameTime_GetSpeed());
        ANM_VM *const vm = &bullet->sprites.flying;
        vm->base_sprite = vm->sprite;
        if (vm->sprite >= M_SLOW_FIRST_SPRITE && vm->sprite <= M_SLOW_SPRITE) {
            Anm_SetSprite(vm, M_SLOW_SPRITE);
        }
    }
}

void BulletPool_EndSlowDown(void)
{
    const float scale = 1.0f / GameTime_GetSpeed();
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        bullet->velocity = Vec3_Scale(bullet->velocity, scale);
        ANM_VM *const vm = &bullet->sprites.flying;
        if (vm->sprite >= M_SLOW_FIRST_SPRITE && vm->sprite <= M_SLOW_SPRITE) {
            Anm_SetSprite(vm, vm->base_sprite);
        }
    }
}
