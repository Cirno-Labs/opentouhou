#include "th11/player/shots.h"

#include "th11/angle.h"
#include "th11/buttons.h"
#include "th11/game_time.h"
#include "th11/playfield.h"
#include "th11/random.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"

#include <string.h>

#define M_SCRIPT_BASE 5
#define M_FIRE_END 14
#define M_TARGET_FLAGS 0xc00021u
#define M_SOURCE_ACTIVE 1u
#define M_SOURCE_CIRCLE 2u
#define M_MOTION_POLAR 1u
#define M_MOTION_ELLIPTICAL 2u

// Holds the damage past which only M_SOFT_SHARE of each M_SOFT_PART
// counts.
#define M_SOFT_CAP 30
#define M_SOFT_SHARE 3
#define M_SOFT_PART 5

// Holds the capped damage past which it counts again from M_HARD_BASE,
// one M_HARD_PART at a time.
#define M_HARD_CAP 70
#define M_HARD_BASE 50
#define M_HARD_PART 5

// Holds the most damage that one sample deals.
#define M_MAX_DAMAGE 80

static const SHOT m_RetaliationShot = {
    .period = 30,
    .damage = 20,
    .width = 24.0f,
    .height = 24.0f,
    .speed = 12.0f,
    .script = 4,
    .hit_script = 5,
    .sound = 24,
};

static int32_t M_Add(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t M_Multiply(const int32_t a, const int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static float M_Quantize(const float value)
{
    const float scaled = (float)(value * 100.0);
    float rounded = scaled;
    // Floats outside this range are already integral; keep signed zero too.
    if (scaled != 0.0f && Math_Abs(scaled) < 0x1p23f) {
        rounded = (float)X87_Ftol(scaled);
        if (rounded > scaled) {
            rounded -= 1.0f;
        }
    }
    return (float)(rounded / 100.0);
}

static void M_SetVelocity(PLAYER_MOTION *const motion)
{
    if ((motion->flags & M_MOTION_POLAR) == 0) {
        X87_SinCosScale(
            motion->angle, motion->speed, &motion->velocity.x,
            &motion->velocity.y);
        motion->velocity.z = 0.0f;
    } else {
        motion->radius = motion->radial_velocity + motion->radius;
        motion->angle = Angle_Normalize(motion->speed + motion->angle);
    }
}

static void M_ComposeMotion(PLAYER_MOTION *const motion)
{
    if ((motion->flags & M_MOTION_POLAR) == 0) {
        motion->pos.x = motion->velocity.x + motion->pos.x;
        motion->pos.y = motion->velocity.y + motion->pos.y;
        motion->pos.z = motion->velocity.z + motion->pos.z;
    } else {
        VEC2 offset;
        if ((motion->flags & M_MOTION_ELLIPTICAL) == 0) {
            X87_SinCosScale(
                motion->angle, motion->radius, &offset.x, &offset.y);
        } else {
            VEC2 local;
            const float angle = Angle_Normalize(motion->angle - motion->tilt);
            X87_SinCosScale(angle, motion->radius, &local.x, &local.y);
            local.x = motion->ellipse_ratio * local.x;
            const float sine = X87_Sin(motion->tilt);
            const float cosine = X87_Cos(motion->tilt);
            offset.x = local.x * cosine - sine * local.y;
            offset.y = local.x * sine + cosine * local.y;
        }
        motion->pos.x = motion->velocity.x + offset.x;
        motion->pos.y = motion->velocity.y + offset.y;
        motion->pos.z = (float)(motion->velocity.z + 0.0);
    }
    motion->pos.x = M_Quantize(motion->pos.x);
    motion->pos.y = M_Quantize(motion->pos.y);
}

static VEC3 M_OptionPosition(const PLAYER_OPTION *const option)
{
    return (VEC3) {
        (float)(option->pos.x * (1.0 / 128.0)),
        (float)(option->pos.y * (1.0 / 128.0)),
        0.0f,
    };
}

static void M_PlaceVm(const ANM_ID id, const VEC3 pos)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        Anm_PlaceAt(vm, Playfield_ToScreen(pos));
    }
}

static float M_AngleDifference(const float target, const float current)
{
    if (target - current > (double)(float)MATH_PI) {
        return (float)(target - (current + (double)(float)MATH_TWO_PI));
    }
    if (current - target > (double)(float)MATH_PI) {
        return (float)(target - (current - (double)(float)MATH_TWO_PI));
    }
    return target - current;
}

static bool M_TargetLost(const PLAYER_TARGET *const target)
{
    return (*target->flags & M_TARGET_FLAGS) != 0;
}

static const PLAYER_TARGET *M_FindTarget(
    const PLAYER_TARGET *target, const VEC3 pos)
{
    const PLAYER_TARGET *closest = nullptr;
    float limit = 80.0f * 80.0f;
    while (target != nullptr) {
        if (!M_TargetLost(target)) {
            const float dx = pos.x - target->pos->x;
            const float dy = pos.y - target->pos->y;
            const float distance = dx * dx + dy * dy;
            if (distance < limit) {
                limit = distance;
                closest = target;
            }
        }
        target = target->next;
    }
    return closest;
}

static void M_UpdateHoming(
    PLAYER_BULLET *const bullet, const PLAYER_SHOT_INPUT *const input,
    const bool retaliation)
{
    if (bullet->state == PLAYER_BULLET_HIT) {
        return;
    }
    if (!retaliation && bullet->target == nullptr) {
        VEC3 pos = bullet->motion.pos;
        pos.y = (float)(pos.y - 128.0);
        bullet->target = M_FindTarget(input->targets, pos);
    }
    const PLAYER_TARGET *target = bullet->target;
    if (retaliation && target != nullptr && M_TargetLost(target)) {
        bullet->target = nullptr;
        target = nullptr;
    }
    float speed;
    if (target != nullptr && !M_TargetLost(target)) {
        const float dy = target->pos->y - bullet->motion.pos.y;
        const float dx = target->pos->x - bullet->motion.pos.x;
        const float direction = X87_Atan2(dy, dx);
        float difference = M_AngleDifference(direction, bullet->motion.angle);
        speed = bullet->motion.speed;
        if (bullet->timer.current >= (retaliation ? 240 : 40)) {
            bullet->motion.speed = (float)(speed + (double)0.2f);
            if (!retaliation) {
                return;
            }
            speed = bullet->motion.speed;
        } else {
            if (!retaliation && Math_Abs(difference) >= MATH_PI_RATIO(2, 3)) {
                difference = 0.0f;
            }
            const float absolute = Math_Abs(difference);
            if (!(absolute >= (double)(float)MATH_QUARTER_PI)) {
                if (Math_Abs(difference) < MATH_PI_RATIO(1, 12)) {
                    speed = (float)(speed + (double)0.1f);
                    if (speed > 16.0f) {
                        speed = 16.0f;
                    }
                }
            } else {
                speed = (float)(speed - (double)0.3f);
                if (speed < 4.0f) {
                    speed = 4.0f;
                }
            }
            const float turn = retaliation ? 0.1f : 0.04f;
            bullet->motion.angle = Angle_Normalize(
                (float)(difference * (double)turn + bullet->motion.angle));
        }
    } else {
        if (!retaliation && target != nullptr) {
            bullet->target = nullptr;
        }
        speed = (float)(bullet->motion.speed + (double)0.1f);
        if (speed > 16.0f) {
            speed = 16.0f;
        }
    }
    bullet->motion.speed = speed;
    if (retaliation && bullet->timer.current >= 120) {
        Anm_Remove(&bullet->vm);
    }
}

static void M_RunFireCallback(
    PLAYER_SHOTS *const shots, PLAYER_BULLET *const bullet)
{
    const SHOT *const shot = bullet->shot;
    if (shot == &shots->retaliation_shot) {
        bullet->target = shots->tracked;
        if (bullet->target != nullptr
            && Math_Abs(bullet->target->pos->x) > 224.0) {
            bullet->target = nullptr;
        }
    } else if (shot->on_fire == SHOT_FIRE_HOMING) {
        bullet->target = nullptr;
    } else if (shot->on_fire == SHOT_FIRE_OPTION_ANGLE) {
        const ANM_VM *const vm =
            Anm_Find(shots->movement->options[shot->option - 1].vm);
        if (vm != nullptr) {
            bullet->motion.angle = Angle_Normalize(vm->float_vars[0]);
        }
    } else if (shot->on_fire == SHOT_FIRE_RANDOM_ACCELERATION) {
        const float random = Random_F32Signed();
        bullet->acceleration = (float)(random * (double)0.002f);
    }
}

static void M_RunUpdateCallback(
    PLAYER_SHOTS *const shots, PLAYER_BULLET *const bullet,
    const PLAYER_SHOT_INPUT *const input)
{
    const SHOT *const shot = bullet->shot;
    if (shot == &shots->retaliation_shot
        || shot->on_update == SHOT_MOVE_HOMING) {
        M_UpdateHoming(bullet, input, shot == &shots->retaliation_shot);
    } else if (shot->on_update == SHOT_MOVE_GRAVITY) {
        if (bullet->state == PLAYER_BULLET_HIT) {
            return;
        }
        bullet->motion.velocity.y =
            (float)(bullet->motion.velocity.y
                    - (double)(input->special_gravity ? 0.6f : 0.38f));
        bullet->motion.velocity.x =
            bullet->acceleration + bullet->motion.velocity.x;
        bullet->motion.angle = Angle_Normalize(
            X87_Atan2(bullet->motion.velocity.y, bullet->motion.velocity.x));
        const float squared =
            bullet->motion.velocity.x * bullet->motion.velocity.x
            + bullet->motion.velocity.y * bullet->motion.velocity.y;
        bullet->motion.speed = X87_Sqrt(squared);
    } else if (shot->on_update == SHOT_MOVE_OPTION) {
        bullet->motion.pos =
            M_OptionPosition(&shots->movement->options[shot->option - 1]);
        bullet->motion.pos.x =
            shot->offset_x - bullet->motion.velocity.x + bullet->motion.pos.x;
        bullet->motion.pos.y =
            shot->offset_y - bullet->motion.velocity.y + bullet->motion.pos.y;
    }
}

static void M_SpawnShot(
    PLAYER_SHOTS *const shots, const SHOT *const shot, const VEC3 pos)
{
    if (shot->kind == SHOT_KIND_LASER && shots->laser_active[shot->option]) {
        return;
    }
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &shots->bullets[i];
        if (bullet->state != PLAYER_BULLET_FREE) {
            continue;
        }
        bullet->state = PLAYER_BULLET_FLYING;
        bullet->shot = shot;
        FrameTimer_Reset(&bullet->timer);
        bullet->damage = shot->damage;
        bullet->motion.pos = shot->option == 0
            ? pos
            : M_OptionPosition(&shots->movement->options[shot->option - 1]);
        if (shot->kind == SHOT_KIND_LASER) {
            shots->laser_active[shot->option] = true;
        }
        bullet->motion.speed = shot->speed;
        if (shot->angle >= 1000.0 && shot->option != 0) {
            const float random = Random_F32Signed();
            bullet->motion.angle = Angle_Normalize(
                (float)(shots->movement->options[shot->option - 1].angle
                        + random * (double)(float)MATH_PI / 12.0));
            const float speed_random = Random_F32Signed();
            bullet->motion.speed = speed_random + speed_random + shot->speed;
        } else if (shot->angle >= 995.0 && shot->option != 0) {
            bullet->motion.angle = Angle_Normalize(
                shots->movement->options[shot->option - 1].angle);
        } else {
            bullet->motion.angle = Angle_Normalize(shot->angle);
        }
        M_SetVelocity(&bullet->motion);
        bullet->motion.pos.x =
            shot->offset_x - bullet->motion.velocity.x + bullet->motion.pos.x;
        bullet->motion.pos.y =
            shot->offset_y - bullet->motion.velocity.y + bullet->motion.pos.y;
        bullet->vm = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT,
            shot->script + M_SCRIPT_BASE, PLAYER_SHOT_LAYER);
        ANM_VM *const vm = Anm_Find(bullet->vm);
        if (vm != nullptr && vm->flag_27) {
            vm->rotation.z = shot->angle;
            vm->rotation_changed = true;
        }
        bullet->auxiliary_vm = 0;
        M_RunFireCallback(shots, bullet);
        if (shot->sound >= 0) {
            Sound_PlayEffectAt(shot->sound, bullet->motion.pos.x);
        }
        M_PlaceVm(bullet->vm, bullet->motion.pos);
        return;
    }
}

static const SHOT_LIST *M_GetShotList(const PLAYER_SHOTS *const shots)
{
    const PLAYER_MOVEMENT *const movement = shots->movement;
    const SHOT_TYPE *const type = movement->shot_type;
    int32_t level = g_Session->player.power / g_Session->player.power_unit;
    if (g_Session->run.character * PARTNER_COUNT + g_Session->run.partner
        == 4) {
        level += (type->power_levels + 1) * movement->mode;
    } else if (movement->focused) {
        level += type->power_levels + 1;
    }
    return &type->lists[level];
}

static bool M_Outside(const VEC3 pos, const float width, const float height)
{
    return pos.x + width <= -192.0 || pos.x - width >= 192.0
        || pos.y + height <= 0.0 || pos.y - height >= 448.0;
}

static void M_EndLaser(PLAYER_SHOTS *const shots, PLAYER_BULLET *const bullet)
{
    Anm_Interrupt(bullet->vm, 1);
    Anm_Interrupt(bullet->auxiliary_vm, 1);
    bullet->state = PLAYER_BULLET_HIT;
    shots->laser_active[bullet->shot->option] = false;
}

static void M_Box(
    const VEC3 pos, const float width, const float height, VEC2 *const lower,
    VEC2 *const upper)
{
    lower->x = (float)(pos.x - width * 0.5);
    lower->y = (float)(pos.y - height * 0.5);
    upper->x = (float)(pos.x + width * 0.5);
    upper->y = (float)(pos.y + height * 0.5);
}

static bool M_BoxesOverlap(
    const VEC2 lower, const VEC2 upper, const VEC2 minimum, const VEC2 maximum)
{
    return !(
        lower.y > maximum.y || lower.x > maximum.x || upper.y < minimum.y
        || upper.x < minimum.x);
}

static int32_t M_HitBullet(
    PLAYER_SHOTS *const shots, PLAYER_BULLET *const bullet,
    const bool bomb_active)
{
    if (!bullet->hitting) {
        Anm_Interrupt(bullet->vm, 2);
        bullet->hitting = true;
    }
    bullet->hit_this_frame = true;
    int32_t damage = bullet->damage;
    const SHOT *const shot = bullet->shot;
    if (shot->kind == SHOT_KIND_LASER) {
        damage = bullet->timer.current != bullet->timer.previous
                && bullet->timer.current % 4 == 0
            ? damage
            : 0;
    }
    if (shot->kind != SHOT_KIND_LASER && shot->kind != SHOT_KIND_PIERCING) {
        const ANM_VM *const old_vm = Anm_Find(bullet->vm);
        const float angle = old_vm != nullptr ? old_vm->rotation.z : 0.0f;
        Anm_Remove(&bullet->vm);
        int32_t script = shot->hit_script + M_SCRIPT_BASE;
        if (shot->kind == SHOT_KIND_MISSILE && bomb_active) {
            script++;
            damage = M_Add(damage, bullet->damage / 3);
        }
        bullet->vm = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT, script, PLAYER_SHOT_LAYER);
        ANM_VM *const vm = Anm_Find(bullet->vm);
        if (vm != nullptr) {
            vm->rotation_changed = true;
            vm->rotation.z = angle;
        }
        bullet->motion.pos.z = 0.1f;
        bullet->state = PLAYER_BULLET_HIT;
        bullet->motion.speed = (float)(bullet->motion.speed * 0.125);
        M_PlaceVm(bullet->vm, bullet->motion.pos);
    }
    if (shot->kind == SHOT_KIND_PIERCING && bullet->damage > 1) {
        bullet->damage /= 10;
        if (bullet->damage <= 0) {
            bullet->damage = 1;
        }
    } else if (shot->kind == SHOT_KIND_MISSILE) {
        Sound_PlayEffectAt(SOUND_EFFECT_MISSILE, bullet->motion.pos.x);
    } else if (shot->kind == SHOT_KIND_SPLASH) {
        Player_AddDamageCircle(
            shots, bullet->motion.pos, 32.0f, 1.4f, 13, bullet->damage / 3);
    }
    return damage;
}

static bool M_SourceTouches(
    const PLAYER_DAMAGE_SOURCE *const source, const VEC3 pos, const VEC3 size,
    const VEC2 minimum, const VEC2 maximum)
{
    if ((source->flags & M_SOURCE_CIRCLE) != 0) {
        const float dx = source->motion.pos.x - pos.x;
        const float dy = source->motion.pos.y - pos.y;
        const float distance = dx * dx + dy * dy;
        const double reach = source->radius * source->radius;
        return !(reach < distance);
    }
    if (source->angle == 0.0f) {
        return !(
            source->motion.pos.x - source->width * 0.5 > maximum.x
            || source->motion.pos.x + source->width * 0.5 < minimum.x
            || source->motion.pos.y - source->height * 0.5 > maximum.y
            || source->motion.pos.y + source->height * 0.5 < minimum.y);
    }
    const float dx = pos.x - source->motion.pos.x;
    const float dy = pos.y - source->motion.pos.y;
    const float angle = -source->angle;
    const float sine = X87_Sin(angle);
    const float cosine = X87_Cos(angle);
    const float x = dx * cosine - sine * dy;
    const float y = dx * sine + cosine * dy;
    return !(
        -source->width * 0.5 > x + size.x * 0.5
        || source->width * 0.5 < x - size.x * 0.5
        || -source->height * 0.5 > y + size.y * 0.5
        || source->height * 0.5 < y - size.y * 0.5);
}

RESULT Player_CreateShots(
    PLAYER_SHOTS *const shots, const PLAYER_MOVEMENT *const movement)
{
    memset(shots, 0, sizeof(*shots));
    FAIL_IF(
        movement == nullptr || movement->shot_type == nullptr
            || movement->primary == nullptr,
        "player shots need initialized movement");
    const SHOT_TYPE *const type = movement->shot_type;
    FAIL_IF(
        g_Session->run.character < 0
            || g_Session->run.character >= CHARACTER_COUNT
            || g_Session->run.partner < 0
            || g_Session->run.partner >= PARTNER_COUNT,
        "player choice is invalid");
    const int32_t modes = g_Session->run.character == CHARACTER_MARISA
            && g_Session->run.partner == 1
        ? 5
        : 2;
    FAIL_IF(
        type->power_levels < 0 || type->power_levels > PLAYER_OPTION_COUNT
            || type->power_unit <= 0 || type->lists == nullptr
            || type->list_count < (type->power_levels + 1) * modes,
        "player shot layout is invalid");
    for (int32_t i = 0; i < type->list_count; i++) {
        const SHOT_LIST *const list = &type->lists[i];
        FAIL_IF(
            list->count < 0 || (list->count > 0 && list->shots == nullptr),
            "player shot list is invalid");
        for (int32_t j = 0; j < list->count; j++) {
            const SHOT *const shot = &list->shots[j];
            FAIL_IF(
                shot->period <= 0 || shot->option < 0
                    || shot->option > PLAYER_OPTION_COUNT
                    || shot->on_fire >= SHOT_FIRE_COUNT
                    || shot->on_update >= SHOT_MOVE_COUNT
                    || shot->other_callback != 0 || shot->on_hit != 0,
                "player shot is invalid");
            FAIL_IF(
                shot->option == 0
                    && (shot->on_fire == SHOT_FIRE_OPTION_ANGLE
                        || shot->on_update == SHOT_MOVE_OPTION),
                "player callback needs an option");
        }
    }
    shots->movement = movement;
    shots->retaliation_shot = m_RetaliationShot;
    FrameTimer_Set(&shots->fire_timer, -1);
    return OK;
}

void Player_DestroyShots(PLAYER_SHOTS *const shots)
{
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        Anm_Remove(&shots->bullets[i].vm);
        Anm_Remove(&shots->bullets[i].auxiliary_vm);
    }
    memset(shots, 0, sizeof(*shots));
}

void Player_UpdateFiring(
    PLAYER_SHOTS *const shots, const bool alive, const bool can_fire,
    const uint16_t word)
{
    if (!can_fire) {
        FrameTimer_Set(&shots->fire_timer, -1);
        shots->tracked = nullptr;
        shots->tracking_locked = false;
        return;
    }
    if (!alive) {
        shots->tracked = nullptr;
        shots->tracking_locked = false;
        return;
    }
    if (shots->fire_timer.current < 0) {
        if (shots->movement->wrap >= PLAYER_WRAP_LEFT
            || (word & BUTTONS_MASK_shoot) == 0) {
            return;
        }
        FrameTimer_Set(&shots->fire_timer, 0);
    }
    if (shots->fire_timer.current != shots->fire_timer.previous) {
        const SHOT_LIST *const list = M_GetShotList(shots);
        for (int32_t i = 0; i < list->count; i++) {
            const SHOT *const shot = &list->shots[i];
            if (shots->fire_timer.current % shot->period == shot->phase) {
                M_SpawnShot(shots, shot, shots->movement->pos);
            }
        }
    }
    if (shots->fire_timer.current >= M_FIRE_END) {
        if ((word & BUTTONS_MASK_shoot) != 0) {
            FrameTimer_Advance(&shots->fire_timer, -14.0f, GameTime_GetSpeed());
        } else {
            FrameTimer_Set(&shots->fire_timer, -1);
        }
    } else {
        FrameTimer_Tick(&shots->fire_timer, GameTime_GetSpeed());
    }
}

void Player_UpdateShots(
    PLAYER_SHOTS *const shots, const PLAYER_SHOT_INPUT *const input)
{
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &shots->bullets[i];
        if (bullet->state == PLAYER_BULLET_FREE) {
            continue;
        }
        const SHOT *const shot = bullet->shot;
        if (shot->kind == SHOT_KIND_LASER
            && bullet->state == PLAYER_BULLET_FLYING
            && (shots->fire_timer.current < 0
                || shots->movement->option_count <= shot->option - 1)) {
            M_EndLaser(shots, bullet);
        }
        if (shot->kind == SHOT_KIND_LASER
            && bullet->state == PLAYER_BULLET_FLYING
            && (input->blocked || !input->host_present)) {
            M_EndLaser(shots, bullet);
        }
        if (shot->kind == SHOT_KIND_LASER && !bullet->hit_this_frame
            && bullet->state == PLAYER_BULLET_FLYING && bullet->hitting) {
            Anm_Interrupt(bullet->vm, 3);
            bullet->hitting = false;
        }
        bullet->hit_this_frame = false;
        M_RunUpdateCallback(shots, bullet, input);
        M_SetVelocity(&bullet->motion);
        M_ComposeMotion(&bullet->motion);
        ANM_VM *const vm = Anm_Find(bullet->vm);
        if (vm == nullptr) {
            bullet->state = PLAYER_BULLET_FREE;
            Anm_Remove(&bullet->auxiliary_vm);
            bullet->vm = 0;
            continue;
        }
        if (shot->kind != SHOT_KIND_LASER && bullet->timer.current >= 10
            && vm->sprite_data != nullptr
            && M_Outside(
                bullet->motion.pos, vm->sprite_data->width * vm->scale_x,
                vm->sprite_data->height * vm->scale_y)) {
            const VEC3 pos = bullet->motion.pos;
            if (!(shot->kind == SHOT_KIND_MISSILE && !(pos.x <= -224.0)
                  && !(pos.x >= 224.0) && !(pos.y < -32.0f))) {
                Anm_Remove(&bullet->vm);
                bullet->state = PLAYER_BULLET_FREE;
                continue;
            }
        }
        M_PlaceVm(bullet->vm, bullet->motion.pos);
        if (bullet->auxiliary_vm != 0) {
            if (Anm_Find(bullet->auxiliary_vm) == nullptr) {
                bullet->auxiliary_vm = 0;
            } else {
                M_PlaceVm(bullet->auxiliary_vm, bullet->motion.pos);
            }
        }
        if (vm->flag_27) {
            vm->rotation.z = bullet->motion.angle;
            vm->rotation_changed = true;
        }
        FrameTimer_Tick(&bullet->timer, GameTime_GetSpeed());
    }
}

void Player_UpdateDamageSources(PLAYER_SHOTS *const shots)
{
    for (int32_t i = 0; i < PLAYER_DAMAGE_SOURCE_COUNT; i++) {
        PLAYER_DAMAGE_SOURCE *const source = &shots->damage_sources[i];
        if ((source->flags & M_SOURCE_ACTIVE) == 0) {
            continue;
        }
        M_SetVelocity(&source->motion);
        M_ComposeMotion(&source->motion);
        source->radius = source->growth + source->radius;
        source->angle = source->angular_velocity + source->angle;
        FrameTimer_Advance(&source->lifetime, -1.0f, GameTime_GetSpeed());
        if (source->lifetime.current <= 0) {
            source->flags &= ~M_SOURCE_ACTIVE;
        }
    }
}

int32_t Player_CapDamage(int32_t damage)
{
    if (damage < M_SOFT_CAP) {
        return damage;
    }
    // Huge sums wrap around 32 bits instead of overflowing.
    const int32_t above = M_Multiply(M_Add(damage, -M_SOFT_CAP), M_SOFT_SHARE);
    damage = M_Add(above / M_SOFT_PART, M_SOFT_CAP);
    if (damage < M_HARD_CAP) {
        return damage;
    }
    damage = (damage - M_HARD_BASE) / M_HARD_PART + M_HARD_BASE;
    return damage >= M_MAX_DAMAGE ? M_MAX_DAMAGE : damage;
}

int32_t Player_CalcShotDamage(
    PLAYER_SHOTS *const shots, const VEC3 pos, const VEC3 size,
    const bool frame_changed, const bool bomb_active,
    const int32_t special_damage)
{
    if (!frame_changed) {
        return 0;
    }
    int32_t damage = 0;
    VEC2 minimum;
    VEC2 maximum;
    M_Box(pos, size.x, size.y, &minimum, &maximum);
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &shots->bullets[i];
        if (bullet->state == PLAYER_BULLET_FREE
            || bullet->state == PLAYER_BULLET_HIT) {
            continue;
        }
        VEC2 lower;
        VEC2 upper;
        M_Box(
            bullet->motion.pos, bullet->shot->width, bullet->shot->height,
            &lower, &upper);
        if (!M_BoxesOverlap(lower, upper, minimum, maximum)
            || (bullet->shot->kind != SHOT_KIND_LASER && lower.y < -0.0f)
            || (bullet->shot->kind == SHOT_KIND_LASER && maximum.y < -0.0f)) {
            continue;
        }
        damage = M_Add(damage, M_HitBullet(shots, bullet, bomb_active));
    }
    damage = M_Add(damage, special_damage);
    for (int32_t i = 0; i < PLAYER_DAMAGE_SOURCE_COUNT; i++) {
        PLAYER_DAMAGE_SOURCE *const source = &shots->damage_sources[i];
        if ((source->flags & M_SOURCE_ACTIVE) == 0
            || (source->lifetime.current != source->lifetime.previous
                && source->lifetime.current % source->period == 0)
            || !M_SourceTouches(source, pos, size, minimum, maximum)) {
            continue;
        }
        damage = M_Add(damage, source->damage);
        source->accumulated = M_Add(source->accumulated, source->damage);
        if (source->limit <= source->accumulated) {
            source->damage = 0;
        }
    }
    damage = Player_CapDamage(damage);
    if (damage != 0) {
        Session_AddScore((damage / 10 + 10) / 10);
    }
    return damage;
}

void Player_AddDamageCircle(
    PLAYER_SHOTS *const shots, const VEC3 pos, const float radius,
    const float growth, const int32_t lifetime, const int32_t damage)
{
    for (int32_t i = 0; i < PLAYER_DAMAGE_SOURCE_COUNT; i++) {
        PLAYER_DAMAGE_SOURCE *const source = &shots->damage_sources[i];
        if ((source->flags & M_SOURCE_ACTIVE) != 0) {
            continue;
        }
        memset(source, 0, sizeof(*source));
        source->flags = M_SOURCE_ACTIVE | M_SOURCE_CIRCLE;
        source->motion.pos = pos;
        source->radius = radius;
        source->growth = growth;
        FrameTimer_Set(&source->lifetime, lifetime);
        source->damage = damage;
        source->limit = 999999;
        source->period = 4;
        return;
    }
}

void Player_TrackTarget(
    PLAYER_SHOTS *const shots, const PLAYER_TARGET *const target)
{
    if (!shots->tracking_locked) {
        shots->tracked = target;
    }
    shots->tracking_locked = true;
}

void Player_DropTarget(
    PLAYER_SHOTS *const shots, const PLAYER_TARGET *const target)
{
    if (shots->tracked == target) {
        shots->tracked = nullptr;
        shots->tracking_locked = false;
    }
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        if (shots->bullets[i].target == target) {
            shots->bullets[i].target = nullptr;
        }
    }
}

void Player_FireRetaliationShot(
    PLAYER_SHOTS *const shots, const VEC3 pos, const float angle)
{
    shots->retaliation_shot.angle = angle;
    M_SpawnShot(shots, &shots->retaliation_shot, pos);
}
