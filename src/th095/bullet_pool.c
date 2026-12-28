#include "th095/bullet_pool.h"

#include "th095/anm.h"
#include "th095/game_time.h"
#include "th095/item_pool.h"
#include "th095/player.h"
#include "th095/render.h"
#include "th095/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/random.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 14
#define M_DRAW_PRIORITY 14
#define M_ANM_SLOT PLAYER_EFFECT_ANM_SLOT
#define M_DEPTH 0.1f
#define M_SPAWN_REWIND_FRAMES 4.0f
#define M_START_FAST_FRAMES 16
#define M_START_FAST_BOOST 5.0f
#define M_STILL_SPEED 0.0001f
#define M_KEEP_ANGLE -990.0f
#define M_KEEP_SPEED -999.0f
#define M_RESET_SPEED 4.5f
#define M_HALF_WIDTH 192.0f
#define M_WIDTH 384.0f
#define M_HEIGHT 448.0f
// The sprite widths up to which a cleared bullet's burst takes a color of
// the 16 or the 8 color palette; wider ones take the 4 color one.
#define M_SMALL_WIDTH 16.0f
#define M_MEDIUM_WIDTH 32.0f
// A bullet near Aya counts 1 up to 16 pixels wide, 4 up to 32 and 10 up
// to 64; a wider one counts nothing.
#define M_LARGE_WIDTH 64.0f
#define M_NEAR_SMALL 1
#define M_NEAR_MEDIUM 4
#define M_NEAR_LARGE 10
// The script of bullet.anm that bursts where a photo clears a bullet.
#define M_SCRIPT_CLEARED 0x126
// The second set of sprites of each type, for redirected bullets.
#define M_REDIRECTED_SCRIPTS 0x10
#define M_DIM_ALPHA 0x40
#define M_FADE_IN_FRAMES 30
#define M_TURNS                                                                \
    (BULLET_FLAG_TURN | BULLET_FLAG_TURN_AT_PLAYER | BULLET_FLAG_TURN_TO)
#define M_BOUNCES (BULLET_FLAG_BOUNCE | BULLET_FLAG_BOUNCE_NO_BOTTOM)
// A command flag that ECL scripts still set: it does nothing and starts
// the next command at once.
#define M_FLAG_STAY_OUTSIDE 0x2000u

typedef enum {
    M_INTERRUPT_FADE = 1,
    M_INTERRUPT_FLY = 2,
    M_INTERRUPT_SPAWN_1 = 7,
} M_INTERRUPT;

// The first script of each type in bullet.anm; its colors follow it.
static const int16_t m_TypeScripts[BULLET_TYPE_COUNT] = {
    0,   16,  32,  48,  64,  80,  96,  111, 127, 143, 159, 175,
    211, 219, 227, 235, 243, 283, 296, 251, 259, 267, 275, 191,
};

static const float m_TypeHitboxes[BULLET_TYPE_COUNT] = {
    4.0f,  6.0f, 6.0f, 4.0f, 4.0f, 4.0f,  4.0f, 4.0f,  4.0f, 0.0f, 4.0f, 6.0f,
    10.0f, 8.0f, 8.0f, 8.0f, 8.0f, 28.0f, 6.0f, 10.0f, 8.0f, 8.0f, 8.0f, 6.0f,
};

static const uint8_t m_TypeLayers[BULLET_TYPE_COUNT] = {
    5, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 3, 1, 2, 1, 2, 2, 0, 2, 2, 2, 1, 2, 3,
};

// The burst colours of small, medium and large bullets, the tables one
// after another as at RETAIL_BULLET_BURST_COLORS in replay/th095/
// addresses.h, then the 12 words of th095.exe that follow them there.
// Nothing bounds a bullet's colour but the ECL that fires it; the colour
// also picks its script among the 16, 8 or 4 of its type. A colour past
// the end of its table reads on into the next, and the array holds 16
// colours from the start of each table.
static const uint32_t m_Colors[] = {
    0xff808080, 0xffff1010, 0xffff1010, 0xff801080, 0xff801080, 0xff1010ff,
    0xff1010ff, 0xff108080, 0xff108080, 0xff10ff10, 0xff10ff10, 0xff10ff10,
    0xff808010, 0xff808010, 0xff808010, 0xff808080, 0xff808080, 0xffff1010,
    0xff801080, 0xff1010ff, 0xff108080, 0xff10ff10, 0xff808010, 0xff808080,
    0xffff1010, 0xff1010ff, 0xff10ff10, 0xff808010, 0x004115a0, 0x004115a0,
    0x004115a0, 0x004115a0, 0x004115a0, 0x004115a0, 0x004115a0, 0x00411600,
    0x00413380, 0x00413410, 0x004134a0, 0x00413620,
};
#define M_COLORS_SMALL 0
#define M_COLORS_MEDIUM 16
#define M_COLORS_LARGE 24

static BULLET_POOL m_Pool;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

const BULLET_POOL *const g_BulletPool = &m_Pool;

static void M_SetVelocity(VEC3 *const v, const float angle, const float speed)
{
    X87_SinCosScale(angle, speed, &v->x, &v->y);
}

static void M_Free(BULLET *const bullet)
{
    bullet->state = BULLET_FREE;
    FrameTimer_Set(&bullet->timer, 0);
}

static bool M_Fade(BULLET *const bullet)
{
    if (bullet->state != BULLET_SPAWNING && bullet->state != BULLET_FLYING) {
        return false;
    }
    bullet->state = BULLET_FADING;
    bullet->vm.pending_interrupt = M_INTERRUPT_FADE;
    FrameTimer_Set(&bullet->timer, 0);
    return true;
}

static bool M_IsOutside(const VEC3 pos, const float width, const float height)
{
    return pos.x + width <= -M_HALF_WIDTH || pos.x - width >= M_HALF_WIDTH
        || pos.y + height <= 0.0f || pos.y - height >= M_HEIGHT;
}

static bool M_TouchesRect(
    const BULLET *const bullet, const VEC3 center, const VEC3 size)
{
    const VEC3 half = Vec3_Scale(size, 0.5f);
    const VEC3 min = Vec3_Sub(center, half);
    const VEC3 max = Vec3_Add(center, half);
    const VEC3 box = Vec3_Scale(bullet->hitbox_size, 0.5f);
    const VEC3 bullet_min = Vec3_Sub(bullet->pos, box);
    const VEC3 bullet_max = Vec3_Add(bullet->pos, box);
    return bullet_max.x >= min.x && bullet_min.x <= max.x
        && bullet_max.y >= min.y && bullet_min.y <= max.y;
}

static void M_PlaySound(const BULLET *const bullet)
{
    if (bullet->sound >= 0) {
        Sound_PlayEffect(bullet->sound);
    }
}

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
        angle = Random_F32InRange(shooter->angle1 - shooter->angle2)
            + shooter->angle2;
        break;
    case BULLET_AIM_RING_RANDOM_SPEED:
        *speed = Random_F32InRange(shooter->speed1 - shooter->speed2)
            + shooter->speed2;
        angle += (float)col * MATH_TWO_PI / (float)shooter->columns;
        angle += (float)row * shooter->angle2 + shooter->angle1;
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

// Fires the pattern packed in the bullet's next command and the one after.
// Returns whether the bullet fades after it.
static bool M_FireFromBullet(BULLET *const bullet)
{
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
    shooter.flags = (uint32_t)second->count;
    shooter.angle1 = second->args[0];
    shooter.angle2 = second->args[1];
    memcpy(shooter.commands, bullet->commands, sizeof(shooter.commands));
    BulletPool_FirePattern(&shooter);
    bullet->next_command++;
    return (bits & 0x80000000u) != 0;
}

// Starts the commands from next_command up to the first one that waits:
// one whose flag the bullet lacks is skipped, a command only flag acts and
// goes on, and the others start their behavior and stop.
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
            FrameTimer_Set(&bullet->start_fast.timer, 0);
            break;
        case BULLET_FLAG_ACCELERATE:
            bullet->running |= BULLET_FLAG_ACCELERATE;
            bullet->accelerate.speed = command->args[0];
            const float angle = command->args[1] > M_KEEP_ANGLE
                ? command->args[1]
                : bullet->angle;
            FrameTimer_Set(&bullet->accelerate.timer, 0);
            bullet->accelerate.frames = command->frames;
            bullet->accelerate.accel.z = 0.0f;
            M_SetVelocity(&bullet->accelerate.accel, angle, command->args[0]);
            if (bullet->next_command != 0) {
                M_PlaySound(bullet);
            }
            break;
        case BULLET_FLAG_CURVE:
            bullet->running |= BULLET_FLAG_CURVE;
            bullet->curve.speed = command->args[0];
            bullet->curve.angle = command->args[1];
            FrameTimer_Set(&bullet->curve.timer, 0);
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
            bullet->turn.speed = command->args[1] > M_KEEP_SPEED
                ? command->args[1]
                : bullet->speed;
            FrameTimer_Set(&bullet->turn.timer, 0);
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
            FrameTimer_Set(&bullet->wrap.timer, command->frames);
            break;
        case BULLET_FLAG_WAIT:
            bullet->running |= BULLET_FLAG_WAIT;
            FrameTimer_Set(&bullet->wait.timer, command->frames);
            break;
        case M_FLAG_STAY_OUTSIDE:
            bullet->next_command++;
            continue;
        case BULLET_FLAG_CHANGE_TYPE:
            Anm_StartScript(
                &bullet->vm, M_ANM_SLOT,
                m_TypeScripts[command->frames] + command->count);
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
            if (M_FireFromBullet(bullet)) {
                M_Fade(bullet);
                break;
            }
            continue;
        case BULLET_FLAG_TAG:
            bullet->tag = command->frames;
            bullet->next_command++;
            continue;
        case BULLET_FLAG_JUMP:
            bullet->next_command = command->frames;
            continue;
        default:
            break;
        }
        bullet->next_command++;
        return;
    }
}

static bool M_Spawn(
    const BULLET_SHOOTER *const shooter, const int32_t col, const int32_t row,
    const float aim_angle)
{
    BULLET *bullet = nullptr;
    int32_t index = m_Pool.next_bullet;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (m_Pool.bullets[index].state == BULLET_FREE) {
            bullet = &m_Pool.bullets[index];
            break;
        }
        index = (index + 1) % BULLET_COUNT;
    }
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
    FrameTimer_Set(&bullet->timer, 0);
    bullet->speed = speed;
    bullet->angle = Angle_AddNormalizeWide(angle, 0.0f);
    bullet->pos = shooter->pos;
    bullet->pos.z = M_DEPTH;
    bullet->velocity.z = 0.0f;
    M_SetVelocity(&bullet->velocity, angle, speed);
    bullet->color = shooter->color;
    bullet->type = shooter->type;
    bullet->harmless = false;
    bullet->unphotographed = false;
    Anm_StartScript(
        &bullet->vm, M_ANM_SLOT, m_TypeScripts[shooter->type] + shooter->color);
    bullet->layer = m_TypeLayers[shooter->type];
    bullet->sound = shooter->bullet_sound;
    const float hitbox = m_TypeHitboxes[shooter->type];
    bullet->hitbox_size = (VEC3) { hitbox, hitbox, 0.0f };

    bullet->vm.pending_interrupt = M_INTERRUPT_FLY;
    static const uint32_t spawns[] = {
        BULLET_FLAG_SPAWN_1,
        BULLET_FLAG_SPAWN_2,
        BULLET_FLAG_SPAWN_3,
    };
    for (int32_t i = 0; i < 3; i++) {
        if ((shooter->flags & spawns[i]) != 0) {
            bullet->vm.pending_interrupt = (int16_t)(M_INTERRUPT_SPAWN_1 + i);
            bullet->state = BULLET_SPAWNING;
            const VEC3 back =
                Vec3_Scale(bullet->velocity, M_SPAWN_REWIND_FRAMES);
            bullet->pos = Vec3_Sub(bullet->pos, back);
            break;
        }
    }

    memcpy(bullet->commands, shooter->commands, sizeof(bullet->commands));
    bullet->flags = shooter->flags;
    bullet->running = 0;
    bullet->next_command = shooter->first_command;
    M_RunCommands(bullet);
    Anm_Step(&bullet->vm);
    m_Pool.next_bullet = (index + 1) % BULLET_COUNT;
    return true;
}

static void M_StartFast(BULLET *const bullet)
{
    const FRAME_TIMER *const timer = &bullet->start_fast.timer;
    if (timer->current <= M_START_FAST_FRAMES) {
        const float boost = M_START_FAST_BOOST
            - M_START_FAST_BOOST * timer->elapsed / (float)M_START_FAST_FRAMES;
        M_SetVelocity(&bullet->velocity, bullet->angle, boost + bullet->speed);
    } else {
        bullet->running ^= BULLET_FLAG_START_FAST;
    }
    FrameTimer_Tick(&bullet->start_fast.timer, GameTime_GetSpeed());
}

static void M_Accelerate(BULLET *const bullet)
{
    const float speed = GameTime_GetSpeed();
    if (bullet->accelerate.timer.current >= bullet->accelerate.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_ACCELERATE;
    } else {
        bullet->speed += speed * bullet->accelerate.speed;
        const VEC3 step = Vec3_Scale(bullet->accelerate.accel, speed);
        bullet->velocity = Vec3_Add(bullet->velocity, step);
        if (fabsf(bullet->velocity.x) > M_STILL_SPEED
            || fabsf(bullet->velocity.y) > M_STILL_SPEED) {
            bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
        }
    }
    FrameTimer_Tick(&bullet->accelerate.timer, speed);
}

static void M_Curve(BULLET *const bullet)
{
    const float speed = GameTime_GetSpeed();
    if (bullet->curve.timer.current >= bullet->curve.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_CURVE;
    } else {
        bullet->angle =
            Angle_AddNormalizeWide(bullet->angle, speed * bullet->curve.angle);
        bullet->speed += speed * bullet->curve.speed;
        M_SetVelocity(&bullet->velocity, bullet->angle, bullet->speed);
    }
    FrameTimer_Tick(&bullet->curve.timer, speed);
}

static void M_Turn(BULLET *const bullet, const BULLET_FLAG flag)
{
    float speed;
    if (bullet->turn.timer.current >= bullet->turn.frames) {
        M_PlaySound(bullet);
        bullet->turn.count++;
        if (bullet->turn.count >= bullet->turn.max) {
            bullet->running &= ~(uint32_t)flag;
        }
        if (flag == BULLET_FLAG_TURN) {
            bullet->angle += bullet->turn.angle;
        } else if (flag == BULLET_FLAG_TURN_TO) {
            bullet->angle = bullet->turn.angle;
        } else {
            bullet->angle = Angle_AddNormalizeWide(
                Player_AngleFrom(bullet->pos), bullet->turn.angle);
        }
        bullet->speed = bullet->turn.speed;
        speed = bullet->speed;
        FrameTimer_Set(&bullet->turn.timer, 0);
    } else {
        speed = bullet->speed
            - bullet->turn.timer.elapsed * bullet->speed
                / (float)bullet->turn.frames;
    }
    M_SetVelocity(&bullet->velocity, bullet->angle, speed);
    FrameTimer_Tick(&bullet->turn.timer, GameTime_GetSpeed());
}

static void M_Bounce(BULLET *const bullet)
{
    if (!M_IsOutside(bullet->pos, 0.0f, 0.0f)) {
        return;
    }
    M_PlaySound(bullet);
    if (bullet->pos.x < -M_HALF_WIDTH || bullet->pos.x >= M_HALF_WIDTH) {
        bullet->angle = -bullet->angle - MATH_PI;
        bullet->angle = Angle_AddNormalizeWide(bullet->angle, 0.0f);
    }
    if (bullet->pos.y < 0.0f
        || (bullet->pos.y >= M_HEIGHT
            && (bullet->running & BULLET_FLAG_BOUNCE) != 0)) {
        bullet->angle = -bullet->angle;
    }
    M_SetVelocity(&bullet->velocity, bullet->angle, bullet->bounce.speed);
    bullet->bounce.count++;
    if (bullet->bounce.count >= bullet->bounce.max) {
        bullet->running &= ~(uint32_t)M_BOUNCES;
    }
}

// Counts timer down by a frame, or ends flag once it has run out.
static void M_CountDown(
    BULLET *const bullet, FRAME_TIMER *const timer, const BULLET_FLAG flag)
{
    if (timer->current <= 0) {
        bullet->running ^= flag;
    } else {
        FrameTimer_Advance(timer, -1.0f, GameTime_GetSpeed());
    }
}

static void M_WrapX(BULLET *const bullet)
{
    if (bullet->pos.x < -M_HALF_WIDTH) {
        bullet->pos.x += M_WIDTH;
    } else if (bullet->pos.x > M_HALF_WIDTH) {
        bullet->pos.x -= M_WIDTH;
    }
    M_CountDown(bullet, &bullet->wrap.timer, BULLET_FLAG_WRAP_X);
}

static void M_WrapY(BULLET *const bullet)
{
    if (bullet->pos.y < 0.0f) {
        bullet->pos.y += M_HEIGHT;
    } else if (bullet->pos.y > M_HEIGHT) {
        bullet->pos.y -= M_HEIGHT;
    }
    M_CountDown(bullet, &bullet->wrap.timer, BULLET_FLAG_WRAP_Y);
}

static void M_RunBehaviors(BULLET *const bullet)
{
    const uint32_t running = bullet->running;
    if (running == 0) {
        return;
    }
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

// Moves bullet by its state for a frame and steps its sprite. Returns
// false once it is freed: outside the play area by its sprite's size, or
// at the end of its script.
static bool M_UpdateBullet(BULLET *const bullet)
{
    const float speed = GameTime_GetSpeed();
    switch (bullet->state) {
    case BULLET_SPAWNING:
        bullet->pos =
            Vec3_Add(bullet->pos, Vec3_Scale(bullet->velocity, speed / 2.0f));
        if (bullet->vm.int_vars[0] == 0) {
            break;
        }
        bullet->state = BULLET_FLYING;
        [[fallthrough]];
    case BULLET_FLYING:
        M_RunCommands(bullet);
        M_RunBehaviors(bullet);
        bullet->pos =
            Vec3_Add(bullet->pos, Vec3_Scale(bullet->velocity, speed));
        if (!bullet->harmless
            && Player_HitIfTouching(bullet->pos, bullet->hitbox_size)) {
            bullet->state = BULLET_FADING;
            bullet->vm.pending_interrupt = M_INTERRUPT_FADE;
        }
        break;
    case BULLET_FADING:
        bullet->pos =
            Vec3_Add(bullet->pos, Vec3_Scale(bullet->velocity, speed / 2.0f));
        break;
    default:
        break;
    }
    const ANM_SPRITE *const sprite = bullet->vm.sprite_data;
    if (sprite != nullptr
        && M_IsOutside(bullet->pos, sprite->width, sprite->height)) {
        M_Free(bullet);
        return false;
    }
    if (Anm_Step(&bullet->vm)) {
        M_Free(bullet);
        return false;
    }
    return true;
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    BULLET *tails[BULLET_LAYER_COUNT] = { 0 };
    memset(m_Pool.layers, 0, sizeof(m_Pool.layers));
    m_Pool.count = 0;
    // While a photo holds the play area or a photo transition stands play
    // still, the bullets stay where they are but are counted and drawn.
    const bool held = Anm_IsPhotoHeld() || Anm_IsPhotoTransition();
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (!held && !M_UpdateBullet(bullet)) {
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
        FrameTimer_Tick(&bullet->timer, GameTime_GetSpeed());
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    for (int32_t layer = 0; layer < BULLET_LAYER_COUNT; layer++) {
        for (BULLET *bullet = m_Pool.layers[layer]; bullet != nullptr;
             bullet = bullet->next_drawn) {
            ANM_VM *const vm = &bullet->vm;
            vm->pos_offset = Player_ToScreen(bullet->pos);
            if (vm->follow_heading) {
                vm->rotation.z =
                    Angle_AddNormalizeWide(bullet->angle, MATH_HALF_PI);
                vm->rotation_changed = true;
            }
            Anm_DrawSprite(vm, Render_GetDraw());
        }
    }
    return CHAIN_CONTINUE;
}

RESULT BulletPool_Register(void)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void BulletPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    memset(&m_Pool, 0, sizeof(m_Pool));
}

void BulletPool_ResetShooter(BULLET_SHOOTER *const shooter)
{
    memset(shooter, 0, sizeof(*shooter));
    shooter->bullet_sound = -1;
}

void BulletPool_FirePattern(const BULLET_SHOOTER *const shooter)
{
    const float aim_angle = Player_AngleFrom(shooter->pos);
    for (int32_t row = 0; row < shooter->rows; row++) {
        for (int32_t col = 0; col < shooter->columns; col++) {
            if (!M_Spawn(shooter, col, row, aim_angle)) {
                goto done;
            }
        }
    }
done:
    if ((shooter->flags & BULLET_FLAG_SOUND) != 0) {
        Sound_PlayEffectAt(shooter->sound, shooter->pos.x);
    }
}

int32_t BulletPool_GetTypeScript(const int32_t type)
{
    return m_TypeScripts[type];
}

// Restarts bullet's sprite at the script of its type and color, past
// first scripts.
static void M_RestartSprite(BULLET *const bullet, const int32_t first)
{
    const int32_t script = m_TypeScripts[bullet->type] + first + bullet->color;
    Anm_StartScript(&bullet->vm, M_ANM_SLOT, script);
    bullet->vm.pending_interrupt = M_INTERRUPT_FLY;
}

// Fades vm's alpha from start to goal over frames, linearly.
static void M_FadeAlpha(
    ANM_VM *const vm, const uint32_t start, const uint32_t goal,
    const int32_t frames)
{
    FrameTimer_Set(&vm->interp_time[ANM_INTERP_ALPHA], 0);
    FrameTimer_Set(&vm->interp_end[ANM_INTERP_ALPHA], frames);
    vm->interp_mode[ANM_INTERP_ALPHA] = ANM_EASE_LINEAR;
    vm->color_start = (vm->color_start & 0x00ffffff) | start << 24;
    vm->color_goal = (vm->color_goal & 0x00ffffff) | goal << 24;
}

void BulletPool_RedirectTagged(
    const int32_t tag, const float angle, const float speed, const bool turned)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->tag != tag) {
            continue;
        }
        const float rotation = bullet->vm.rotation.z;
        M_RestartSprite(bullet, M_REDIRECTED_SCRIPTS);
        bullet->vm.follow_heading = false;
        bullet->vm.rotation.z = rotation;
        if (turned) {
            const float kept = speed > M_KEEP_SPEED ? speed : bullet->speed;
            M_SetVelocity(&bullet->velocity, angle + bullet->angle, kept);
        } else {
            M_SetVelocity(&bullet->velocity, angle, speed);
        }
        bullet->harmless = true;
        bullet->unphotographed = true;
        if (turned) {
            Anm_Step(&bullet->vm);
            M_FadeAlpha(&bullet->vm, 0xff, M_DIM_ALPHA, 1);
        }
    }
}

void BulletPool_RestoreAll(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        M_RestartSprite(bullet, 0);
        M_SetVelocity(&bullet->velocity, bullet->angle, bullet->speed);
        bullet->harmless = false;
        bullet->unphotographed = false;
    }
}

void BulletPool_ResetTagged(const int32_t tag)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->tag != tag) {
            continue;
        }
        bullet->flags = 0;
        bullet->running = 0;
        bullet->speed = M_RESET_SPEED;
        M_SetVelocity(&bullet->velocity, bullet->angle, bullet->speed);
    }
}

void BulletPool_FadeInTagged(const int32_t tag)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->tag != tag
            || !bullet->unphotographed) {
            continue;
        }
        M_FadeAlpha(&bullet->vm, M_DIM_ALPHA, 0xff, M_FADE_IN_FRAMES);
    }
}

void BulletPool_FadeAll(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        M_Fade(&m_Pool.bullets[i]);
    }
}

void BulletPool_SetClearRect(const VEC3 center, const VEC3 size)
{
    m_Pool.clear_center = center;
    m_Pool.clear_size = size;
}

const BULLET *BulletPool_CaptureRect(const VEC3 center, const VEC3 size)
{
    BULLET *first = nullptr;
    BULLET *last = nullptr;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->state == BULLET_FADING
            || bullet->unphotographed || !M_TouchesRect(bullet, center, size)) {
            continue;
        }
        if (first == nullptr) {
            first = bullet;
        } else {
            last->next_captured = bullet;
        }
        bullet->next_captured = nullptr;
        last = bullet;
    }
    return first;
}

// Returns whether the point x, y is within the square root of
// radius_squared of pos.
static bool M_IsNear(
    const VEC3 pos, const float x, const float y, const float radius_squared)
{
    const float dy = pos.y - y;
    const float dx = pos.x - x;
    return !(dy * dy + dx * dx > radius_squared);
}

int32_t BulletPool_CountNear(const VEC3 pos, const float radius)
{
    const float radius_squared = radius * radius;
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->state == BULLET_FADING) {
            continue;
        }
        const VEC3 half = Vec3_Scale(bullet->hitbox_size, 0.5f);
        const VEC3 min = Vec3_Sub(bullet->pos, half);
        const VEC3 max = Vec3_Add(bullet->pos, half);
        const float top = min.y + bullet->hitbox_size.y;
        const float bottom = max.y - bullet->hitbox_size.y;
        if (!M_IsNear(pos, min.x, min.y, radius_squared)
            && !M_IsNear(pos, min.x, top, radius_squared)
            && !M_IsNear(pos, max.x, max.y, radius_squared)
            && !M_IsNear(pos, max.x, bottom, radius_squared)) {
            continue;
        }
        const ANM_SPRITE *const sprite = bullet->vm.sprite_data;
        if (sprite == nullptr) {
            continue;
        }
        if (sprite->width <= M_SMALL_WIDTH) {
            count += M_NEAR_SMALL;
        } else if (sprite->width <= M_MEDIUM_WIDTH) {
            count += M_NEAR_MEDIUM;
        } else if (sprite->width <= M_LARGE_WIDTH) {
            count += M_NEAR_LARGE;
        }
    }
    return count;
}

void BulletPool_ClearRect(void)
{
    const VEC3 center = m_Pool.clear_center;
    const VEC3 size = m_Pool.clear_size;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->state == BULLET_FADING
            || bullet->unphotographed || !M_TouchesRect(bullet, center, size)) {
            continue;
        }
        M_Free(bullet);
        const ANM_ID id = Anm_SpawnAt(
            M_ANM_SLOT, M_SCRIPT_CLEARED, Player_ToScreen(bullet->pos));
        ANM_VM *const burst = Anm_Find(id);
        if (burst == nullptr) {
            continue;
        }
        const ANM_SPRITE *const sprite = bullet->vm.sprite_data;
        if (sprite != nullptr) {
            int32_t table = M_COLORS_LARGE;
            if (sprite->width <= M_SMALL_WIDTH) {
                table = M_COLORS_SMALL;
            } else if (sprite->width <= M_MEDIUM_WIDTH) {
                table = M_COLORS_MEDIUM;
            }
            burst->color = m_Colors[table + bullet->color];
        }
        bullet->next_captured = nullptr;
        ItemPool_Spawn(bullet->pos, burst->color);
    }
}
