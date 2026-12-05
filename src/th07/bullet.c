#include "th07/bullet.h"

#include "th07/anm.h"
#include "th07/ascii.h"
#include "th07/game_time.h"
#include "th07/item.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/session.h"
#include "th07/sound.h"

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

#define M_CALC_PRIORITY 12
#define M_DRAW_PRIORITY 10
#define M_ANM_SLOT 0xb
#define M_ANM_SLOT_COUNT 4
#define M_FIRST_SPRITE 0x200
#define M_OUT_OF_BOUNDS_FRAMES 0x80
#define M_START_FAST_FRAMES 16
#define M_GRAZE_FRAMES 16
#define M_CLEAR_FRAMES 10
#define M_FIRST_BONUS 2000
#define M_BONUS_STEP 20
#define M_LASER_ITEM_SPACING 32.0f
#define M_FIRST_LASER_SCRIPT 0x20a
#define M_LASER_ORIGIN_SPRITE 0x292
#define M_LASER_GROW_FRAMES 30
#define M_LASER_GRAZE_INTERVAL 12
// The flying sprites that slowing the game down swaps for its slow sprite.
#define M_SLOW_FIRST_SPRITE 0x260
#define M_SLOW_SPRITE 0x26f
// The bullet type that the bullets turned at a laser take.
#define M_LASER_TURN_TYPE 5
#define M_LASER_MAX_START 640.0f

typedef enum {
    M_SCRIPT_FLYING = 0,
    M_SCRIPT_SPAWNING = 1,
    M_SCRIPT_FADING = 4,
    M_SCRIPT_COUNT = 5,
} M_SCRIPT;

static const int32_t m_TypeScripts[BULLET_TYPE_COUNT][M_SCRIPT_COUNT] = {
    { 512, 530, 531, 532, 527 }, { 513, 533, 534, 535, 528 },
    { 514, 533, 534, 535, 528 }, { 515, 533, 534, 535, 528 },
    { 516, 533, 534, 535, 528 }, { 517, 533, 534, 535, 528 },
    { 518, 533, 534, 535, 528 }, { 519, 536, 536, 536, 529 },
    { 520, 536, 536, 536, 529 }, { 521, 536, 536, 536, 529 },
    { 680, 682, 682, 682, 681 },
};

// Hold the sprite offsets of the colors, for sprites up to 16 high and up
// to 32 high.
static const int32_t m_ColorOffsets16[] = {
    0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 0,
};

static const int32_t m_ColorOffsets32[] = {
    0, 1, 1, 2, 2, 3, 4, 0,
};

static BULLET_MANAGER m_Bullets;
const BULLET_MANAGER *const g_Bullets = &m_Bullets;

static LASER m_SpareLaser;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
// Holds the drops of the last call. ITEM_COUNT spawns in a row fill every
// free item slot, so a later drop would find none.
static ITEM_DROP m_Drops[ITEM_COUNT];
static int32_t m_DropCount;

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

static void M_Drop(const VEC3 pos, const ITEM_TYPE type)
{
    if (m_DropCount < ITEM_COUNT) {
        m_Drops[m_DropCount] = (ITEM_DROP) { pos, type };
        m_DropCount++;
    }
}

static BULLET_DROPS M_GetDrops(void)
{
    return (BULLET_DROPS) { m_Drops, m_DropCount };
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

// Copies src over dst, unless dst runs the same script and the script of
// src has ended, which keeps the sprite of the bullet's last use.
static void M_CopySprite(ANM_VM *const dst, const ANM_VM *const src)
{
    if (dst->script_index != src->script_index || M_IsRunning(src)) {
        *dst = *src;
    }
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
        Sound_Queue(bullet->sound);
    }
}

// Starts the commands of bullet from next_command on, up to the first
// that starts a behavior or has to wait.
static void M_RunCommands(BULLET *const bullet)
{
    for (; bullet->next_command < BULLET_COMMAND_COUNT;
         bullet->next_command++) {
        const BULLET_COMMAND *const command =
            &bullet->commands[bullet->next_command];
        if (command->flag == 0
            || (!command->concurrent && bullet->running != 0)) {
            return;
        }
        if ((bullet->flags & command->flag) == 0) {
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
            bullet->running |= (uint16_t)command->flag;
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
            bullet->running |= (uint16_t)command->flag;
            bullet->bounce.speed =
                command->args[0] >= 0.0f ? command->args[0] : bullet->speed;
            bullet->bounce.max = command->frames;
            bullet->bounce.count = 0;
            break;
        case BULLET_FLAG_STAY_OUTSIDE:
            bullet->keep_outside_frames = command->frames;
            continue;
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
    Timer_Set(&bullet->graze_timer, 0);
    bullet->speed = speed;
    bullet->angle = Angle_AddNormalize(angle, 0.0f);
    bullet->pos = shooter->pos;
    bullet->pos.z = 0.1f;
    // Takes the angle before it is normalized.
    M_SetVelocity(&bullet->velocity, angle, speed * GameTime_GetSpeed());
    bullet->color = shooter->color;
    bullet->pattern_state = 0;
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
    for (int32_t i = 0; i < BULLET_COMMAND_COUNT; i++) {
        bullet->commands[i] = shooter->commands[i];
    }
    bullet->flags = (uint16_t)shooter->flags;
    bullet->running = 0;
    bullet->next_command = 0;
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
            5.0f - Timer_AsFloat(&bullet->start_fast.timer) * 5.0f / 16.0f;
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
        bullet->running &= (uint16_t)~BULLET_FLAG_ACCELERATE;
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
        bullet->running &= (uint16_t)~BULLET_FLAG_CURVE;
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
            bullet->running &= (uint16_t)~flag;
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
                Player_AngleFrom(bullet->pos), bullet->turn.angle);
            break;
        }
        bullet->speed = bullet->turn.speed;
        speed = bullet->speed;
        Timer_Set(&bullet->turn.timer, 0);
    } else {
        speed = bullet->speed
            - Timer_AsFloat(&bullet->turn.timer) * bullet->speed
                / (float)bullet->turn.frames;
    }
    M_SetVelocity(
        &bullet->velocity, bullet->angle, speed * GameTime_GetSpeed());
    Timer_TickAt(&bullet->turn.timer, GameTime_GetSpeed());
}

static void M_Bounce(BULLET *const bullet)
{
    const ANM_SPRITE *const sprite = bullet->sprites.flying.sprite_data;
    if (Playfield_IsInArea(
            bullet->pos.x, bullet->pos.y, sprite->width, sprite->height)) {
        return;
    }
    M_PlaySound(bullet);
    if (bullet->pos.x < 0.0f || bullet->pos.x >= 384.0f) {
        bullet->angle = -bullet->angle - MATH_PI;
        bullet->angle = Angle_AddNormalize(bullet->angle, 0.0f);
    }
    if (bullet->pos.y < 0.0f
        || (bullet->pos.y >= 448.0f
            && (bullet->running & BULLET_FLAG_BOUNCE) != 0)) {
        bullet->angle = -bullet->angle;
    }
    bullet->speed = bullet->bounce.speed;
    M_SetVelocity(
        &bullet->velocity, bullet->angle, bullet->speed * GameTime_GetSpeed());
    bullet->bounce.count++;
    if (bullet->bounce.count >= bullet->bounce.max) {
        bullet->running &=
            (uint16_t)~(BULLET_FLAG_BOUNCE | BULLET_FLAG_BOUNCE_NO_BOTTOM);
    }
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
    if ((bullet->running & (BULLET_FLAG_BOUNCE | BULLET_FLAG_BOUNCE_NO_BOTTOM))
        != 0) {
        M_Bounce(bullet);
    }
}

// Returns false when the bullet left the play area for good.
static bool M_TestBounds(BULLET *const bullet)
{
    const uint16_t turns = BULLET_FLAG_TURN | BULLET_FLAG_TURN_AT_PLAYER
        | BULLET_FLAG_TURN_TO | BULLET_FLAG_BOUNCE
        | BULLET_FLAG_BOUNCE_NO_BOTTOM;
    const ANM_SPRITE *const sprite = bullet->sprites.flying.sprite_data;
    if (Playfield_IsInArea(
            bullet->pos.x, bullet->pos.y, sprite->width, sprite->height)) {
        bullet->out_of_bounds_frames = 0;
        return true;
    }
    if ((bullet->running & turns) != 0) {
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
    M_Drop(bullet->pos, g_Player.clear_item);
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
    M_TestPlayer(bullet);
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
        if (!Anm_Step(&bullet->sprites.spawning[i])) {
            return true;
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
    const LASER *const laser, const VEC3 pos, const VEC3 size)
{
    Player_CheckLaserHit(
        pos, size, laser->pos, laser->angle,
        laser->timer.current % M_LASER_GRAZE_INTERVAL == 0);
}

// Sets the alpha of the beam from the timer over start_frames. The ending
// uses start_frames too, so the beam fades in again as it ends.
static void M_FadeLaser(LASER *const laser)
{
    int32_t alpha = X87_Ftol(
        Timer_AsFloat(&laser->timer) * 255.0f / (float)laser->start_frames);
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
    VEC3 size = {
        .x = laser->end_offset - laser->start_offset,
        .y = laser->width / 2.0f,
    };
    const VEC3 center = {
        .x = (laser->end_offset - laser->start_offset) / 2.0f
            + laser->start_offset + laser->pos.x,
        .y = laser->pos.y,
    };
    const ANM_SPRITE *const sprite = laser->beam.sprite_data;
    if (sprite != nullptr) {
        laser->beam.scale_x = laser->width / sprite->width;
        laser->beam.scale_y =
            (laser->end_offset - laser->start_offset) / sprite->height;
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
                ? Timer_AsFloat(&laser->timer) * laser->width
                    / (float)laser->start_frames
                : 1.2f;
            laser->shown_width = width;
            laser->beam.scale_x = width / 16.0f;
            size.x = width / 2.0f;
        }
        if (laser->timer.current >= laser->hit_start_frame) {
            M_HitLaser(laser, center, size);
        }
        if (laser->timer.current < laser->start_frames) {
            break;
        }
        Timer_Set(&laser->timer, 0);
        laser->state = LASER_FIRING;
        laser->shown_width = laser->width;
        // Tests the player a second time in the frame that starts firing.
        [[fallthrough]];
    case LASER_FIRING:
        M_HitLaser(laser, center, size);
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
                - Timer_AsFloat(&laser->timer) * laser->width
                    / (float)laser->end_frames;
            laser->beam.scale_x = width / 16.0f;
            size.x = width / 2.0f;
        }
        if (laser->timer.current < laser->end_hit_frames) {
            M_HitLaser(laser, center, size);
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

static CHAIN_STATUS M_Update(void *const arg)
{
    while (Item_Update().clear_bullets) {
        const BULLET_DROPS drops = Bullet_ClearAllToItems();
        Item_SpawnDrops(drops.drops, drops.count);
    }
    m_DropCount = 0;
    m_Bullets.count = 0;
    for (int32_t i = 0; i < BULLET_SIZE_CLASS_COUNT; i++) {
        m_Bullets.draw_lists[i] = nullptr;
    }
    // Walks bullet 0 first, then the rest from the last down.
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
    Item_SpawnDrops(m_Drops, m_DropCount);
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
        0.05f,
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
    const ANM_DRAW draw = Playfield_GetDraw();
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Bullets.lasers[i];
        if (laser->active) {
            M_DrawLaser(laser, &draw);
        }
    }
    Item_Draw();
    for (int32_t i = 0; i < BULLET_SIZE_CLASS_COUNT; i++) {
        for (BULLET *bullet = m_Bullets.draw_lists[i]; bullet != nullptr;
             bullet = bullet->next_drawn) {
            M_DrawBullet(bullet, &draw);
        }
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
        case 0x202:
        case 0x204:
        case 0x205:
        case 0x206:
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
        case 0x208:
            size = 5.0f;
            type->size_class = 1;
            break;
        case 0x209:
            size = 8.0f;
            type->size_class = 2;
            break;
        default:
            size = 10.0f;
            type->size_class = 2;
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
        MUST(Anm_Load(M_ANM_SLOT, "data/etama.anm", M_FIRST_SPRITE));
    }
    for (int32_t i = 0; i < BULLET_TYPE_COUNT; i++) {
        BULLET_SPRITES *const type = &m_Bullets.types[i];
        const int32_t *const scripts = m_TypeScripts[i];
        Anm_StartScript(&type->flying, scripts[M_SCRIPT_FLYING]);
        for (int32_t j = 0; j < BULLET_SPAWN_SPRITE_COUNT; j++) {
            Anm_StartScript(&type->spawning[j], scripts[M_SCRIPT_SPAWNING + j]);
        }
        Anm_StartScript(&type->fading, scripts[M_SCRIPT_FADING]);
        type->flying.z_write_off = true;
        for (int32_t j = 0; j < BULLET_SPAWN_SPRITE_COUNT; j++) {
            type->spawning[j].z_write_off = true;
        }
        type->fading.z_write_off = true;
        type->flying.base_sprite = type->flying.sprite;
        FAIL_IF(
            type->flying.sprite_data == nullptr,
            "bullet script %d shows no sprite", scripts[M_SCRIPT_FLYING]);
        M_SetHitbox(type, scripts[M_SCRIPT_FLYING]);
    }
    Item_Reset();
    return OK;
}

static void M_Deleted(void *const arg)
{
    if (!M_KeepsSprites()) {
        for (int32_t i = 0; i < M_ANM_SLOT_COUNT; i++) {
            Anm_Free(M_ANM_SLOT + i);
        }
    }
}

// Clears m_Bullets with memset: a compound literal of its size goes through
// the stack, which overflows Windows' 1 MB.
static void M_Reset(void)
{
    memset(&m_Bullets, 0, sizeof(m_Bullets));
    m_Bullets.clear_item = ITEM_STAR;
}

// Ends laser, which is not ending yet. Drops a clear item at its
// position with at_origin, and every 32 pixels along it with along.
static void M_EndLaser(
    LASER *const laser, const bool at_origin, const bool along)
{
    laser->state = LASER_ENDING;
    Timer_Set(&laser->timer, 0);
    laser->width = laser->shown_width;
    if (at_origin) {
        M_Drop(laser->pos, m_Bullets.clear_item);
    }
    if (!along) {
        return;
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
        M_Drop(pos, m_Bullets.clear_item);
    }
}

// Clears every bullet that is not fading, and ends every laser, except
// those with LASER_FLAG_RESIST_CLEAR unless all_lasers.
static void M_ClearAll(const bool to_items, const bool all_lasers)
{
    m_DropCount = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->state == BULLET_FADING) {
            continue;
        }
        if (to_items) {
            M_Drop(bullet->pos, m_Bullets.clear_item);
            *bullet = (BULLET) {};
        } else {
            bullet->state = BULLET_FADING;
        }
    }
    for (int32_t i = 0; i < LASER_COUNT; i++) {
        LASER *const laser = &m_Bullets.lasers[i];
        if (!laser->active
            || ((laser->flags & LASER_FLAG_RESIST_CLEAR) != 0 && !all_lasers)) {
            continue;
        }
        if (laser->state < LASER_ENDING) {
            M_EndLaser(laser, false, to_items);
        }
        laser->end_hit_frames = 0;
    }
    m_Bullets.clear_frames = M_CLEAR_FRAMES;
}

static bool M_IsLive(const BULLET *const bullet)
{
    return bullet->state != BULLET_FREE && bullet->state != BULLET_FADING;
}

static void M_SetLaserTurnSprites(BULLET *const bullet)
{
    bullet->sprites = m_Bullets.types[M_LASER_TURN_TYPE];
    Anm_RenewPresentation(&bullet->sprites.flying);
    for (int32_t i = 0; i < BULLET_SPAWN_SPRITE_COUNT; i++) {
        Anm_RenewPresentation(&bullet->sprites.spawning[i]);
    }
    Anm_RenewPresentation(&bullet->sprites.fading);
    Anm_SetSprite(
        &bullet->sprites.flying, bullet->sprites.flying.sprite + bullet->color);
}

// Returns whether point, turned by the angle of sin and cos around origin,
// lies in the box of size around center. Only x and y count.
static bool M_IsInTurnedBox(
    const VEC3 point, const VEC3 center, const VEC3 size, const VEC3 origin,
    const float sin, const float cos)
{
    const float dx = point.x - origin.x;
    const float dy = point.y - origin.y;
    const float x = (dx * cos + dy * sin) + origin.x;
    const float y = (dy * cos - dx * sin) + origin.y;
    const float low_x = center.x - size.x / 2.0f;
    const float low_y = center.y - size.y / 2.0f;
    const float high_x = size.x / 2.0f + center.x;
    const float high_y = size.y / 2.0f + center.y;
    return !(x > high_x || x < low_x || y > high_y || y < low_y);
}

// Returns the middle of the beam of laser.
static VEC3 M_LaserMiddle(const LASER *const laser)
{
    const float length = laser->end_offset - laser->start_offset;
    return (VEC3) {
        length / 2.0f + laser->start_offset + laser->pos.x,
        laser->pos.y,
        0.0f,
    };
}

// Sets command index of bullet and adds its flag to the flags. The
// commands start over from the first.
static void M_SetCommand(
    BULLET *const bullet, const int32_t index, const BULLET_COMMAND command)
{
    ASSERT(index >= 0 && index < BULLET_COMMAND_COUNT);
    bullet->commands[index] = command;
    bullet->flags |= (uint16_t)command.flag;
    bullet->next_command = 0;
}

RESULT Bullet_Register(void)
{
    M_Reset();
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.added = M_Added;
    m_CalcElem.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void Bullet_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    memset(&m_Bullets, 0, sizeof(m_Bullets));
}

void Bullet_FirePattern(const BULLET_SHOOTER *const shooter)
{
    if (m_Bullets.count >= BULLET_COUNT) {
        return;
    }
    ASSERT(shooter->type >= 0 && shooter->type < BULLET_TYPE_COUNT);
    const BULLET_SPRITES *const type = &m_Bullets.types[shooter->type];
    const float aim_angle = Player_AngleFrom(shooter->pos);
    bool spawning = true;
    for (int32_t row = 0; spawning && row < shooter->rows; row++) {
        for (int32_t col = 0; spawning && col < shooter->columns; col++) {
            spawning = M_Spawn(shooter, type, col, row, aim_angle);
        }
    }
    if ((shooter->flags & BULLET_FLAG_SOUND) != 0) {
        Sound_Queue(shooter->sound);
    }
}

LASER *Bullet_SpawnLaser(const BULLET_SHOOTER *const shooter)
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
        Anm_InitVm(&laser->origin);
        Anm_SetSprite(
            &laser->origin,
            M_LASER_ORIGIN_SPRITE + m_ColorOffsets16[shooter->color]);
        laser->origin.blend_add = true;
        laser->pos = shooter->pos;
        laser->active = true;
        laser->angle = shooter->angle1;
        if (shooter->aim == BULLET_AIM_FAN_AT_PLAYER) {
            laser->angle += Player_AngleFrom(shooter->pos);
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

void Bullet_ClearAll(void)
{
    M_ClearAll(false, false);
}

void Bullet_ClearAllAndKeptLasers(void)
{
    M_ClearAll(false, true);
}

BULLET_DROPS Bullet_ClearAllToItems(void)
{
    M_ClearAll(true, false);
    return M_GetDrops();
}

BULLET_DROPS Bullet_ClearAllWithBonus(
    const int32_t max_bonus, const bool to_items, int32_t *const total)
{
    m_DropCount = 0;
    int32_t sum = 0;
    int32_t score = M_FIRST_BONUS;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        M_Drop(bullet->pos, m_Bullets.clear_item);
        Ascii_AddPopup(
            bullet->pos, score,
            score >= max_bonus //
                ? COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
                : COLOR_WHITE);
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
            M_EndLaser(laser, to_items, to_items);
        }
        laser->end_hit_frames = 0;
    }
    m_Bullets.clear_frames = M_CLEAR_FRAMES;
    *total = sum;
    return M_GetDrops();
}

BULLET_DROPS Bullet_ClearCircleToItems(const VEC3 pos, const float radius)
{
    m_DropCount = 0;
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
        *bullet = (BULLET) {};
    }
    return M_GetDrops();
}

void Bullet_StopAll(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        bullet->velocity = (VEC3) {};
        bullet->speed = 0.0f;
        bullet->color = 0;
        Anm_SetSprite(
            &bullet->sprites.flying,
            bullet->sprites.flying.base_sprite + bullet->color);
    }
}

int32_t Bullet_Count(void)
{
    return m_Bullets.count;
}

void Bullet_ResetShooter(BULLET_SHOOTER *const shooter)
{
    *shooter = (BULLET_SHOOTER) {};
    shooter->bullet_sound = -1;
}

void Bullet_SetShooterCommand(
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

void Bullet_Spin(const int32_t which)
{
    // The other colors keep the angle of the bullet before; the original
    // reads it uninitialized when no bullet came before.
    float angle = 0.0f;
    bool has_angle = false;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (!M_IsLive(bullet) || bullet->sprites.flying.sprite_data == nullptr
            || bullet->pattern_state != 0) {
            continue;
        }
        if ((which == 1 && bullet->color != 8)
            || (which == 2 && bullet->color != 4)) {
            continue;
        }
        switch (bullet->color) {
        case 2:
        case 4:
            angle = -MATH_PI / (Random_F32() * 60.0f + 180.0f);
            has_angle = true;
            break;
        case 6:
        case 8:
            angle = MATH_PI / (Random_F32() * 60.0f + 180.0f);
            has_angle = true;
            break;
        default:
            ASSERT(has_angle);
            break;
        }
        bullet->speed = 0.3f;
        memset(bullet->commands, 0, sizeof(bullet->commands));
        if (g_Session->run.difficulty < DIFFICULTY_LUNATIC) {
            M_SetCommand(
                bullet, 0,
                (BULLET_COMMAND) {
                    .args = { 1.0f / 60.0f, angle },
                    .frames = 60,
                    .flag = BULLET_FLAG_CURVE,
                });
        } else {
            M_SetCommand(
                bullet, 0,
                (BULLET_COMMAND) {
                    .args = { 1.0f / 190.0f, angle },
                    .frames = 240,
                    .flag = BULLET_FLAG_CURVE,
                });
        }
        bullet->pattern_state = 1;
    }
}

void Bullet_TurnAtLaserEdges(const int32_t frame)
{
    for (int32_t li = 0; li < LASER_COUNT; li++) {
        const LASER *const laser = &m_Bullets.lasers[li];
        // Only lasers 0 and 1 can match.
        if (!laser->active || frame % 2 != li || laser->state >= LASER_ENDING) {
            continue;
        }
        const VEC3 size = {
            laser->end_offset - laser->start_offset,
            laser->width,
            0.0f,
        };
        const VEC3 middle = M_LaserMiddle(laser);
        float s;
        float c;
        X87_SinCos(laser->angle, &s, &c);
        for (int32_t n = 0; n < BULLET_COUNT; n++) {
            BULLET *const bullet = &m_Bullets.bullets[n];
            if (!M_IsLive(bullet)
                || bullet->sprites.flying.sprite_data == nullptr
                || !M_IsInTurnedBox(
                    bullet->pos, middle, size, laser->pos, s, c)) {
                continue;
            }
            if (bullet->pattern_state > 0) {
                bullet->pattern_state--;
            }
            if (bullet->pattern_state != 0) {
                continue;
            }
            if (bullet->speed > 0.5f) {
                bullet->speed -= 0.1f;
            }
            const float along = c * bullet->velocity.y + s * bullet->velocity.x;
            bullet->angle = Angle_AddNormalize(
                laser->angle, along >= 0.0f ? MATH_HALF_PI : -MATH_HALF_PI);
            X87_SinCosScale(
                bullet->angle, GameTime_GetSpeed() * bullet->speed,
                &bullet->velocity.x, &bullet->velocity.y);
            bullet->pattern_state = 10;
            M_SetLaserTurnSprites(bullet);
        }
    }
}

void Bullet_DeflectOffLasers(const int32_t frame)
{
    for (int32_t li = 0; li < LASER_COUNT; li++) {
        const LASER *const laser = &m_Bullets.lasers[li];
        if (!laser->active || frame % 3 != li % 3
            || laser->state >= LASER_ENDING) {
            continue;
        }
        const VEC3 size = {
            laser->end_offset - laser->start_offset,
            laser->width * 1.5f,
            0.0f,
        };
        const VEC3 middle = M_LaserMiddle(laser);
        float s;
        float c;
        X87_SinCos(laser->angle, &s, &c);
        const float nx = -s;
        const float ny = c;
        for (int32_t n = 0; n < BULLET_COUNT; n++) {
            BULLET *const bullet = &m_Bullets.bullets[n];
            if (!M_IsLive(bullet)
                || bullet->sprites.flying.sprite_data == nullptr
                || bullet->pattern_state == li + 1 || bullet->pattern_state < 0
                || !M_IsInTurnedBox(
                    bullet->pos, middle, size, laser->pos, s, c)) {
                continue;
            }
            if (g_Session->run.difficulty < DIFFICULTY_HARD) {
                bullet->speed *= Random_F32() * 0.3f + 0.7f;
            } else {
                bullet->speed *= Random_F32() * 0.4f + 0.8f;
            }
            const float along =
                nx * bullet->velocity.x + ny * bullet->velocity.y;
            if (along >= 0.0f) {
                bullet->velocity.x = nx;
                bullet->velocity.y = ny;
            } else {
                bullet->velocity.x = -nx;
                bullet->velocity.y = -ny;
            }
            M_SetLaserTurnSprites(bullet);
            bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
            // Unlike the turn at a laser's edge, not scaled by the game
            // speed.
            X87_SinCosScale(
                bullet->angle, bullet->speed, &bullet->velocity.x,
                &bullet->velocity.y);
            bullet->pattern_state =
                g_Session->run.difficulty < DIFFICULTY_HARD ? -1 : li + 1;
        }
    }
}

void Bullet_SlowDown(void)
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

void Bullet_EndSlowDown(void)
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

void Bullet_TurnBelow(const VEC3 pos)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (bullet->pattern_state == 0 && bullet->pos.y > pos.y
            && bullet->pos.y < 352.0f && pos.x - 16.0f < bullet->pos.x
            && pos.x + 16.0f > bullet->pos.x) {
            M_SetCommand(
                bullet, 0,
                (BULLET_COMMAND) {
                    .args = {
                        -bullet->speed / 180.0f,
                        (i & 1) != 0 ? 0.05235988f : -0.05235988f,
                    },
                    .frames = 160,
                    .flag = BULLET_FLAG_CURVE,
                });
            bullet->pattern_state = 1;
        }
    }
}

void Bullet_AimTurned(void)
{
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Bullets.bullets[i];
        if (bullet->state == BULLET_FREE || bullet->pattern_state != 1) {
            continue;
        }
        M_SetCommand(
            bullet, 0,
            (BULLET_COMMAND) {
                .args = { 0.026666667f, Player_AngleFrom(bullet->pos) },
                .frames = 90,
                .flag = BULLET_FLAG_ACCELERATE,
            });
        bullet->commands[1].flag = 0;
        bullet->pattern_state = 2;
    }
}

void Bullet_ClearToBossStars(void)
{
    m_Bullets.clear_item = ITEM_BOSS_STAR;
}
