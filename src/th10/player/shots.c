#include "th10/player/shots.h"

#include "th10/anm.h"
#include "th10/bomb.h"
#include "th10/buttons.h"
#include "th10/frame_timer.h"
#include "th10/game_time.h"
#include "th10/player/character.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <math.h>

#define M_FIRE_CYCLE 15
#define M_LASER_SCRIPT 16
#define M_SCRIPT_BASE 5
#define M_OPTION_SCRIPT 0x11
#define M_FULL_POWER_SCRIPT 0x14
#define M_POWER_PER_OPTION 20
#define M_PLAY_AREA_HALF_WIDTH 192.0f
#define M_PLAY_AREA_HEIGHT 448.0f
#define M_TARGET_REACH 224.0f
#define M_SCREEN_X 224.0f
#define M_SCREEN_Y 16.0f
#define M_FREE_FRAME 10
#define M_MIN_OPTION_EASE 30
// Counts the history entries between two trailing options.
#define M_TRAIL_LENGTH 8
// The interrupts that a held option's VM takes as it holds and lets go.
#define M_HOLD_INTERRUPT 3
#define M_RELEASE_INTERRUPT 6

// Gives the first option row of each option count, into the shot type's
// rows.
static const int32_t m_FirstOptionRow[PLAYER_OPTION_COUNT + 1] = {
    0, 0, 1, 3, 6,
};

static VEC3 M_PointToPos(const PLAYER_POINT point)
{
    return (VEC3) { (float)point.x * 0.01f, (float)point.y * 0.01f, 0.0f };
}

static void M_SetVelocity(PLAYER_BULLET *const bullet)
{
    X87_SinCosScale(
        bullet->angle, bullet->speed, &bullet->velocity.x, &bullet->velocity.y);
    bullet->velocity.z = 0.0f;
}

static float M_SnapToHundredths(const float value)
{
    return (float)floor(value * 100.0f) * 0.01f;
}

static void M_Move(PLAYER_BULLET *const bullet)
{
    M_SetVelocity(bullet);
    bullet->pos.x = M_SnapToHundredths(bullet->pos.x + bullet->velocity.x);
    bullet->pos.y = M_SnapToHundredths(bullet->pos.y + bullet->velocity.y);
    bullet->pos.z += bullet->velocity.z;
}

// Turns vm with the bullet when its script asks for it.
static void M_TurnVm(ANM_VM *const vm, const float angle)
{
    if (vm != nullptr && vm->flag_27) {
        vm->rotation.z = angle;
        vm->rotation_changed = true;
    }
}

// Places the VM that id names and its children at pos in the play area.
static void M_PlaceVm(const ANM_ID id, const VEC3 pos)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm == nullptr) {
        return;
    }
    const VEC3 screen = { pos.x + M_SCREEN_X, pos.y + M_SCREEN_Y, pos.z };
    vm->pos = screen;
    if (vm->prev_child != nullptr) {
        return;
    }
    for (ANM_VM *child = vm->next_child; child != nullptr;
         child = child->next_child) {
        child->pos = screen;
    }
}

static ANM_ID M_Spawn(const ANM_SPAWN spawn, const int32_t script)
{
    return Anm_Spawn(spawn, PLAYER_ANM_SLOT, script, PLAYER_SHOT_LAYER);
}

static void M_StartBullet(
    PLAYER *const player, PLAYER_BULLET *const bullet, const SHOT *const shot)
{
    bullet->state = PLAYER_BULLET_FLYING;
    bullet->shot = shot;
    FrameTimer_Reset(&bullet->timer);
    bullet->pos = shot->option == 0
        ? player->pos
        : M_PointToPos(player->options[shot->option - 1].pos);
    if (shot->kind == SHOT_KIND_LASER) {
        player->laser_active[shot->option] = true;
    }
    bullet->speed = shot->speed;
    bullet->angle = Angle_AddNormalize(shot->angle, 0.0f);
    M_SetVelocity(bullet);
    bullet->pos.x += shot->offset_x - bullet->velocity.x;
    bullet->pos.y += shot->offset_y - bullet->velocity.y;
    bullet->vm = M_Spawn(ANM_SPAWN_PRIMARY_BACK, shot->script + M_SCRIPT_BASE);
    M_TurnVm(Anm_Find(bullet->vm), shot->angle);
    bullet->laser_vm = shot->kind == SHOT_KIND_LASER
        ? M_Spawn(ANM_SPAWN_PRIMARY_BACK, M_LASER_SCRIPT)
        : 0;
}

static void M_Fire(
    PLAYER *const player, const SHOT *const shot, const int32_t frame)
{
    if (shot->kind == SHOT_KIND_LASER && player->laser_active[shot->option]) {
        return;
    }
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->bullets[i];
        if (bullet->state != PLAYER_BULLET_FREE) {
            continue;
        }
        M_StartBullet(player, bullet, shot);
        if (shot->on_fire != nullptr) {
            shot->on_fire(player, bullet, frame);
        }
        if (shot->sound >= 0) {
            Sound_PlayEffectAt(shot->sound, bullet->pos.x);
        }
        return;
    }
}

static void M_FireShots(PLAYER *const player, const int32_t frame)
{
    const SHOT_LIST *const list = Player_GetShotList(
        &player->shot_type, g_Session->player.power, player->focused);
    for (int32_t i = 0; i < list->count; i++) {
        const SHOT *const shot = &list->shots[i];
        if (frame % shot->period == shot->phase) {
            M_Fire(player, shot, frame);
        }
    }
}

static bool M_IsOutside(const VEC3 pos, const ANM_VM *const vm)
{
    const float margin_x = vm->sprite_height * vm->scale_x;
    const float margin_y = vm->sprite_width * vm->scale_y;
    return pos.x + margin_x <= -M_PLAY_AREA_HALF_WIDTH
        || pos.x - margin_x >= M_PLAY_AREA_HALF_WIDTH
        || pos.y + margin_y <= 0.0f || pos.y - margin_y >= M_PLAY_AREA_HEIGHT;
}

// Ends a flying laser: its scripts fade out and its firing point may fire
// again.
static void M_EndLaser(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    Anm_Interrupt(bullet->vm, 1);
    Anm_Interrupt(bullet->laser_vm, 1);
    bullet->state = PLAYER_BULLET_HIT;
    player->laser_active[bullet->shot->option] = false;
}

static void M_UpdateLaser(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    const bool flying = bullet->state == PLAYER_BULLET_FLYING;
    if (flying
        && (player->fire_timer.current < 0
            || bullet->shot->option - 1 >= player->option_count)) {
        M_EndLaser(player, bullet);
    }
    if (!bullet->hit_this_frame && bullet->state == PLAYER_BULLET_FLYING
        && bullet->hitting) {
        Anm_Interrupt(bullet->vm, 3);
        bullet->hitting = false;
    }
}

static void M_UpdateBullet(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    const bool laser = bullet->shot->kind == SHOT_KIND_LASER;
    if (laser) {
        M_UpdateLaser(player, bullet);
    }
    bullet->hit_this_frame = false;
    if (bullet->shot->on_update != nullptr) {
        bullet->shot->on_update(player, bullet);
    }
    M_Move(bullet);
    ANM_VM *const vm = Anm_Find(bullet->vm);
    if (vm == nullptr) {
        bullet->state = PLAYER_BULLET_FREE;
        Anm_Remove(&bullet->laser_vm);
        bullet->vm = 0;
        return;
    }
    if (!laser && bullet->timer.current >= M_FREE_FRAME
        && M_IsOutside(bullet->pos, vm)) {
        Anm_Remove(&bullet->vm);
        bullet->state = PLAYER_BULLET_FREE;
        return;
    }
    const VEC3 screen = {
        bullet->pos.x + M_SCREEN_X,
        bullet->pos.y + M_SCREEN_Y,
        bullet->pos.z,
    };
    vm->pos = screen;
    if (bullet->laser_vm != 0) {
        ANM_VM *const laser_vm = Anm_Find(bullet->laser_vm);
        if (laser_vm == nullptr) {
            bullet->laser_vm = 0;
        } else {
            laser_vm->pos = screen;
        }
    }
    M_TurnVm(vm, bullet->angle);
    FrameTimer_Tick(&bullet->timer, GameTime_GetSpeed());
}

static void M_HitWithBullet(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    const ANM_VM *const old = Anm_Find(bullet->vm);
    const float angle = old == nullptr ? 0.0f : old->rotation.z;
    Anm_Remove(&bullet->vm);
    bullet->vm = M_Spawn(
        ANM_SPAWN_PRIMARY_BACK, bullet->shot->hit_script + M_SCRIPT_BASE);
    ANM_VM *const vm = Anm_Find(bullet->vm);
    if (vm != nullptr) {
        vm->rotation.z = angle;
        vm->rotation_changed = true;
    }
    bullet->pos.z = 0.1f;
    bullet->state = PLAYER_BULLET_HIT;
    bullet->speed *= 0.125f;
}

// Returns the damage of bullet to the box from min to max of an enemy at
// pos, and runs what its hit does.
static int32_t M_CalcBulletDamage(
    PLAYER *const player, PLAYER_BULLET *const bullet, const VEC3 pos,
    const VEC3 min, const VEC3 max)
{
    const SHOT *const shot = bullet->shot;
    const float half_width = shot->width * 0.5f;
    const float half_height = shot->height * 0.5f;
    const VEC3 bullet_min = {
        bullet->pos.x - half_width,
        bullet->pos.y - half_height,
        0.0f,
    };
    const VEC3 bullet_max = {
        bullet->pos.x + half_width,
        bullet->pos.y + half_height,
        0.0f,
    };
    if (bullet_min.y > max.y || bullet_min.x > max.x || bullet_max.y < min.y
        || bullet_max.x < min.x) {
        return 0;
    }
    const bool laser = shot->kind == SHOT_KIND_LASER;
    if ((!laser && bullet_min.y < 0.0f) || (laser && max.y < 0.0f)) {
        return 0;
    }
    if (shot->on_hit != nullptr && shot->on_hit(player, bullet, pos)) {
        return 0;
    }
    if (!bullet->hitting) {
        Anm_Interrupt(bullet->vm, 2);
        bullet->hitting = true;
    }
    bullet->hit_this_frame = true;
    const bool laser_tick = bullet->timer.current != bullet->timer.previous
        && bullet->timer.current % 4 == 0;
    const int32_t damage = !laser || laser_tick ? shot->damage : 0;
    if (!laser) {
        M_HitWithBullet(player, bullet);
    }
    if (shot->kind == SHOT_KIND_SPLASH) {
        Player_AddDamageSource(
            player, bullet->pos, 32.0f, 1.4f, 13, shot->damage / 3);
    }
    return damage;
}

static int32_t M_CalcSourceDamage(
    PLAYER_DAMAGE_SOURCE *const source, const VEC3 pos)
{
    const FRAME_TIMER *const lifetime = &source->lifetime;
    if (!source->active
        || (lifetime->current != lifetime->previous
            && lifetime->current % source->interval == 0)) {
        return 0;
    }
    const float dy = source->pos.y - pos.y;
    const float dx = source->pos.x - pos.x;
    if (source->radius * source->radius < dx * dx + dy * dy) {
        return 0;
    }
    const int32_t damage = source->damage;
    source->damage_dealt += damage;
    if (source->damage_limit <= source->damage_dealt) {
        source->damage = 0;
    }
    return damage;
}

void Player_TargetBullet(
    PLAYER *const player, PLAYER_BULLET *const bullet, const int32_t frame)
{
    const PLAYER_TARGET *const target = player->homing_target;
    bullet->target = target != nullptr && fabsf(target->pos.x) <= M_TARGET_REACH
        ? target
        : nullptr;
}

void Player_SteerHomingBullet(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    if (bullet->state == PLAYER_BULLET_HIT) {
        return;
    }
    if (bullet->target != nullptr && bullet->target->lost) {
        bullet->target = nullptr;
    }
    const PLAYER_TARGET *const target = bullet->target;
    if (target == nullptr) {
        bullet->speed = fminf(bullet->speed + 0.1f, 16.0f);
        return;
    }
    const float to_target =
        X87_Atan2(target->pos.y - bullet->pos.y, target->pos.x - bullet->pos.x);
    float turn = to_target - bullet->angle;
    if (turn > MATH_PI) {
        turn = to_target - (MATH_TWO_PI + bullet->angle);
    } else if (bullet->angle - to_target > MATH_PI) {
        turn = to_target - (bullet->angle - MATH_TWO_PI);
    }
    if (bullet->timer.current >= 120) {
        bullet->speed += 0.2f;
        return;
    }
    float speed = bullet->speed;
    if (fabsf(turn) >= MATH_QUARTER_PI) {
        speed = fmaxf(speed - 0.3f, 4.0f);
    } else if (fabsf(turn) < MATH_PI_RATIO(1, 12)) {
        speed = fminf(speed + 0.1f, 16.0f);
    }
    bullet->angle = Angle_AddNormalize(turn * 0.2f, bullet->angle);
    bullet->speed = speed;
}

void Player_PinLaserToOption(PLAYER *const player, PLAYER_BULLET *const bullet)
{
    const SHOT *const shot = bullet->shot;
    const VEC3 option = M_PointToPos(player->options[shot->option - 1].pos);
    bullet->pos.x = shot->offset_x - bullet->velocity.x + option.x;
    bullet->pos.y = shot->offset_y - bullet->velocity.y + option.y;
    bullet->pos.z = option.z;
}

// Restarts the full power glow of each of the four options.
static void M_StartFullPowerGlow(PLAYER *const player)
{
    const int32_t script = M_FULL_POWER_SCRIPT + g_Session->run.shot_type;
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &player->options[i];
        Anm_Remove(&option->full_power_vm);
        option->full_power_vm = M_Spawn(ANM_SPAWN_PRIMARY_FRONT, script);
    }
}

static PLAYER_POINT M_ScaleRow(const SHOT_OPTION_PLACE *const place)
{
    return (PLAYER_POINT) {
        (int32_t)(100.0f * place->x),
        (int32_t)(100.0f * place->y),
    };
}

static bool M_IsShotType(const CHARACTER character, const int32_t shot_type)
{
    return g_Session->run.character == character
        && g_Session->run.shot_type == shot_type;
}

static PLAYER_POINT M_AddPoints(const PLAYER_POINT a, const PLAYER_POINT b)
{
    return (PLAYER_POINT) { a.x + b.x, a.y + b.y };
}

// Places option at its offset for the focus, from the row of its count.
static void M_PlaceOption(
    PLAYER *const player, PLAYER_OPTION *const option, const int32_t row)
{
    option->offset = M_ScaleRow(&player->shot_type.options[row]);
    option->offset_focused =
        M_ScaleRow(&player->shot_type.options_focused[row]);
    const PLAYER_POINT *const offset =
        player->focused ? &option->offset_focused : &option->offset;
    option->pos = M_AddPoints(player->fixed_pos, *offset);
    option->target = option->pos;
}

// Places option on the position history, for Player_TrailOption. While
// focused, it keeps the offset it trails at, and a new option takes the
// focused row's (the first) or the one of the option before it.
static void M_PlaceTrailOption(
    PLAYER *const player, PLAYER_OPTION *const option, const int32_t row)
{
    const SHOT_TYPE *const shot_type = &player->shot_type;
    if (!player->focused) {
        option->offset = M_ScaleRow(&shot_type->options[row]);
    }
    option->offset_focused = M_ScaleRow(&shot_type->options_focused[row]);
    const int32_t first = option->index * M_TRAIL_LENGTH;
    option->target = player->history[first + M_TRAIL_LENGTH];
    if (player->focused && !option->active) {
        option->offset = option->index == 0
            ? M_ScaleRow(&shot_type->options_focused[row])
            : player->options[option->index - 1].offset;
    }
    option->update = Player_TrailOption;
    option->pos = player->history[first];
}

// Places option at its unfocused offset, for Player_HoldOptionOnFocus. An
// option that is out while focused keeps its place.
static void M_PlaceHeldOption(
    PLAYER *const player, PLAYER_OPTION *const option, const int32_t row)
{
    option->offset = M_ScaleRow(&player->shot_type.options[row]);
    if (!player->focused || !option->active) {
        option->target = M_AddPoints(player->fixed_pos, option->offset);
        option->offset_focused = option->target;
    }
    option->pos = player->fixed_pos;
    option->update = Player_HoldOptionOnFocus;
}

static void M_StartOption(
    PLAYER *const player, PLAYER_OPTION *const option, const int32_t count)
{
    const int32_t row = m_FirstOptionRow[count] + option->index;
    const bool held = M_IsShotType(CHARACTER_MARISA, 2);
    if (M_IsShotType(CHARACTER_MARISA, 0)) {
        M_PlaceTrailOption(player, option, row);
    } else if (held) {
        M_PlaceHeldOption(player, option, row);
    } else {
        M_PlaceOption(player, option, row);
    }
    option->vm = M_Spawn(
        ANM_SPAWN_PRIMARY_BACK, M_OPTION_SCRIPT + g_Session->run.shot_type);
    if (held && player->focused) {
        Anm_Interrupt(option->vm, M_HOLD_INTERRUPT);
    }
    option->active = true;
}

void Player_TrailOption(PLAYER *const player, PLAYER_OPTION *const option)
{
    PLAYER_POINT *const history = player->history;
    const int32_t first = option->index * M_TRAIL_LENGTH;
    const int32_t last = first + M_TRAIL_LENGTH;
    option->target = history[last];
    if (!player->focused) {
        option->offset = (PLAYER_POINT) {
            option->target.x - player->fixed_pos.x,
            option->target.y - player->fixed_pos.y,
        };
    } else {
        history[last] = M_AddPoints(player->fixed_pos, option->offset);
        float fraction = 1.0f / M_TRAIL_LENGTH;
        for (int32_t point = first + 1; point < last; point++) {
            const PLAYER_POINT from = history[first];
            const PLAYER_POINT to = history[last];
            history[point] = (PLAYER_POINT) {
                (int32_t)((double)(to.x - from.x) * fraction + from.x),
                (int32_t)((double)(to.y - from.y) * fraction + from.y),
            };
            fraction += 1.0f / M_TRAIL_LENGTH;
        }
    }
    option->target = M_AddPoints(player->fixed_pos, option->offset);
    option->was_focused = player->focused;
}

void Player_HoldOptionOnFocus(PLAYER *const player, PLAYER_OPTION *const option)
{
    if (!player->focused) {
        if (option->was_focused) {
            Anm_Interrupt(option->vm, M_RELEASE_INTERRUPT);
        }
        option->offset_focused = option->pos;
    } else {
        if (!option->was_focused) {
            Anm_Interrupt(option->vm, M_HOLD_INTERRUPT);
        }
        option->target = option->offset_focused;
    }
    option->was_focused = player->focused;
}

void Player_RefreshOptions(PLAYER *const player)
{
    const int32_t power = g_Session->player.power;
    if (power >= SESSION_POWER_MAX) {
        M_StartFullPowerGlow(player);
    } else {
        for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
            Anm_Interrupt(player->options[i].full_power_vm, 1);
        }
    }
    int32_t count = power / M_POWER_PER_OPTION;
    if (count > PLAYER_OPTION_COUNT) {
        count = PLAYER_OPTION_COUNT;
    }
    if (player->option_count == count) {
        return;
    }
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &player->options[i];
        if (i < count) {
            Anm_Remove(&option->vm);
            option->index = i;
            M_StartOption(player, option, count);
        } else {
            option->active = false;
            Anm_Interrupt(option->vm, 1);
        }
        option->jump = true;
    }
    player->option_count = count;
}

void Player_MoveOptions(PLAYER *const player)
{
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &player->options[i];
        if (!option->active) {
            continue;
        }
        const PLAYER_POINT *const offset =
            player->focused ? &option->offset_focused : &option->offset;
        option->target = M_AddPoints(player->fixed_pos, *offset);
        if (option->update != nullptr) {
            option->update(player, option);
        }
        if (option->jump) {
            option->jump = false;
            option->pos = option->target;
        } else if (player->option_ease >= M_MIN_OPTION_EASE) {
            const int32_t ease = player->option_ease;
            const PLAYER_POINT step = {
                (option->target.x - option->pos.x) * ease / 100,
                (option->target.y - option->pos.y) * ease / 100,
            };
            if (step.x != 0 || step.y != 0) {
                option->pos.x += step.x;
                option->pos.y += step.y;
            } else {
                option->pos = option->target;
            }
        }
        const VEC3 pos = M_PointToPos(option->pos);
        M_PlaceVm(option->vm, pos);
        M_PlaceVm(option->full_power_vm, pos);
    }
}

void Player_UpdateFiring(PLAYER *const player)
{
    if (player->state != PLAYER_ALIVE) {
        player->homing_target = nullptr;
        return;
    }
    const bool held = (g_Buttons->word & BUTTONS_MASK_shoot) != 0;
    FRAME_TIMER *const timer = &player->fire_timer;
    if (timer->current < 0) {
        if (!held) {
            return;
        }
        FrameTimer_Set(timer, 0);
    }
    if (timer->current != timer->previous) {
        M_FireShots(player, timer->current);
    }
    const float speed = GameTime_GetSpeed();
    if (timer->current < M_FIRE_CYCLE) {
        FrameTimer_Tick(timer, speed);
    } else if (held) {
        FrameTimer_Advance(timer, -(float)M_FIRE_CYCLE, speed);
    } else {
        FrameTimer_Set(timer, -1);
    }
}

void Player_UpdateShots(PLAYER *const player)
{
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->bullets[i];
        if (bullet->state != PLAYER_BULLET_FREE) {
            M_UpdateBullet(player, bullet);
        }
    }
}

int32_t Player_CalcShotDamage(
    PLAYER *const player, const VEC3 pos, const VEC3 size)
{
    if (player->state_timer.current == player->state_timer.previous) {
        return 0;
    }
    const VEC3 min = { pos.x - size.x * 0.5f, pos.y - size.y * 0.5f, 0.0f };
    const VEC3 max = { pos.x + size.x * 0.5f, pos.y + size.y * 0.5f, 0.0f };
    int32_t total = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &player->bullets[i];
        if (bullet->state == PLAYER_BULLET_FLYING) {
            total += M_CalcBulletDamage(player, bullet, pos, min, max);
        }
    }
    total += Bomb_CalcDamage(pos);
    for (int32_t i = 0; i < PLAYER_DAMAGE_SOURCE_COUNT; i++) {
        total += M_CalcSourceDamage(&player->damage_sources[i], pos);
    }
    if (total != 0) {
        Session_AddScore((total / 10 + 10) / 10);
    }
    return total;
}
