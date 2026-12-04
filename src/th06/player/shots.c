#include "th06/player/shots.h"

#include "th06/anm.h"
#include "th06/effect.h"
#include "th06/game_manager.h"
#include "th06/player/player.h"
#include "th06/player/shot_type.h"
#include "th06/session.h"
#include "th06/sound.h"

#include "core/base/color.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/timer.h"

#define M_SCRIPT_HIT_OFFSET 0x20
#define M_FIRE_FRAMES 30
#define M_HOMING_FRAMES 40
#define M_MAX_SHOT_SPEED 10.0f
#define M_NO_TARGET -100.0f
#define M_EFFECT_SHOT_HIT ((EFFECT_TYPE)(EFFECT_PARTICLE + 1))

// Tells M_FireShots what happened to a shot of the power level.
typedef enum {
    M_FIRE_FIRED = 0,
    M_FIRE_FIRED_LAST = 1,
    M_FIRE_SKIPPED = -1,
    M_FIRE_SKIPPED_LAST = -2,
} M_FIRE;

static void M_Box(
    const VEC3 pos, const VEC3 size, VEC3 *const min, VEC3 *const max)
{
    min->x = pos.x - size.x / 2.0f;
    min->y = pos.y - size.y / 2.0f;
    max->x = size.x / 2.0f + pos.x;
    max->y = size.y / 2.0f + pos.y;
}

static bool M_Overlap(
    const VEC3 a_min, const VEC3 a_max, const VEC3 b_min, const VEC3 b_max)
{
    return !(
        a_min.x > b_max.x || a_max.x < b_min.x || a_min.y > b_max.y
        || a_max.y < b_min.y);
}

// Makes a rising shot weaker and larger after a hit.
static void M_Weaken(PLAYER_BULLET *const bullet)
{
    bullet->damage = (int16_t)(bullet->damage / 4);
    if (bullet->damage == 0) {
        bullet->damage = 1;
    }
    switch (bullet->vm.script_index) {
    case 0x441:
        bullet->size.x = 32.0f;
        bullet->size.y = 32.0f;
        break;
    case 0x442:
        bullet->size.x = 42.0f;
        bullet->size.y = 42.0f;
        break;
    case 0x443:
    case 0x444:
        bullet->size.x = 48.0f;
        bullet->size.y = 48.0f;
        break;
    default:
        break;
    }
    if (bullet->timer.current % 6 == 0) {
        Effect_Spawn(M_EFFECT_SHOT_HIT, bullet->pos, 1, COLOR_WHITE);
    }
}

static M_FIRE M_FireShot(
    PLAYER_BULLET *const bullet, const int32_t index, const int32_t frame)
{
    const SHOT_TABLE *const levels = Player_GetShotType()->tables;
    int32_t level = 0;
    while (level < SHOT_TABLE_COUNT - 1
           && g_Session->player.power >= levels[level].max_power) {
        level++;
    }
    const SHOT_TABLE *const table = &levels[level];
    const SHOT *const shot = &table->shots[index];
    const bool last = index >= table->count - 1;
    bool fires;
    if (shot->type == PLAYER_BULLET_LASER) {
        TIMER *const timer = &g_Player.shots.laser_timers[shot->phase];
        fires = timer->current == 0;
        if (fires) {
            Timer_Set(timer, shot->interval);
            bullet->laser = shot->phase;
            bullet->option = shot->option;
            bullet->laser_offset_x = shot->offset_x;
        }
    } else {
        fires = frame % shot->interval == shot->phase;
    }
    if (!fires) {
        return last ? M_FIRE_SKIPPED_LAST : M_FIRE_SKIPPED;
    }
    Anm_StartScript(&bullet->vm, shot->script);
    bullet->pos = shot->option == 0 //
        ? g_Player.pos
        : g_Player.options.pos[shot->option - 1];
    bullet->pos.x += shot->offset_x;
    bullet->pos.y += shot->offset_y;
    bullet->pos.z = 0.495f;
    bullet->size = (VEC3) { shot->size_x, shot->size_y, 1.0f };
    bullet->angle = shot->angle;
    bullet->speed = shot->speed;
    bullet->velocity.x = X87_Cos(shot->angle) * shot->speed;
    bullet->velocity.y = X87_Sin(shot->angle) * shot->speed;
    Timer_Set(&bullet->timer, 0);
    bullet->type = (PLAYER_BULLET_TYPE)shot->type;
    bullet->damage = shot->damage;
    if (shot->sound >= 0) {
        Sound_Queue(shot->sound);
    }
    return last ? M_FIRE_FIRED_LAST : M_FIRE_FIRED;
}

// Fires the shots of the power level for frame of the burst, each into
// the next free bullet. A shot that does not fire leaves the bullet for
// the next shot. When the bullets run out, the shots left do not fire.
static void M_FireShots(const int32_t frame)
{
    int32_t index = 0;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &g_Player.shots.bullets[i];
        if (bullet->state != PLAYER_BULLET_FREE) {
            continue;
        }
        while (true) {
            const M_FIRE fire = M_FireShot(bullet, index, frame);
            if (fire == M_FIRE_FIRED || fire == M_FIRE_FIRED_LAST) {
                bullet->vm.pos.x = bullet->pos.x;
                bullet->vm.pos.y = bullet->pos.y;
                bullet->vm.pos.z = 0.495f;
                bullet->state = PLAYER_BULLET_FLYING;
            }
            if (fire == M_FIRE_FIRED_LAST || fire == M_FIRE_SKIPPED_LAST) {
                return;
            }
            index++;
            if (fire == M_FIRE_FIRED) {
                break;
            }
        }
    }
}

static void M_Home(PLAYER_BULLET *const bullet)
{
    const VEC3 target = g_Player.homing_target;
    float x;
    float y;
    float len;
    if (target.x > M_NO_TARGET && bullet->timer.current < M_HOMING_FRAMES
        && Timer_HasTicked(&bullet->timer)) {
        x = target.x - bullet->pos.x;
        y = target.y - bullet->pos.y;
        len = X87_Sqrt(x * x + y * y) / (bullet->speed / 4.0f);
        if (len < 1.0f) {
            len = 1.0f;
        }
        x = x / len + bullet->velocity.x;
        y = y / len + bullet->velocity.y;
        len = X87_Sqrt(x * x + y * y);
        bullet->speed = len > M_MAX_SHOT_SPEED ? M_MAX_SHOT_SPEED : len;
        if (bullet->speed < 1.0f) {
            bullet->speed = 1.0f;
        }
        bullet->velocity.x = x * bullet->speed / len;
        bullet->velocity.y = y * bullet->speed / len;
    } else if (bullet->speed < M_MAX_SHOT_SPEED) {
        bullet->speed += 0.33333334f;
        x = bullet->velocity.x;
        y = bullet->velocity.y;
        len = X87_Sqrt(x * x + y * y);
        bullet->velocity.x = x * bullet->speed / len;
        bullet->velocity.y = y * bullet->speed / len;
    }
}

// Keeps a laser on its option, reaching from the top of the play area.
// The laser then still moves by its velocity in the frame.
static void M_HoldLaser(PLAYER_BULLET *const bullet)
{
    const int32_t frames = g_Player.shots.laser_timers[bullet->laser].current;
    if (frames == 70 || frames == 1) {
        bullet->vm.pending_interrupt = 1;
    }
    bullet->pos = g_Player.options.pos[bullet->option - 1];
    bullet->pos.x += bullet->laser_offset_x;
    bullet->pos.y /= 2.0f;
    bullet->pos.z = 0.44f;
    bullet->vm.scale_y = bullet->pos.y * 2.0f / 14.0f;
    bullet->size.y = bullet->pos.y * 2.0f;
}

void Player_StartFiring(void)
{
    if (g_Player.shots.fire_timer.current < 0) {
        Timer_Set(&g_Player.shots.fire_timer, 0);
    }
}

void Player_UpdateFiring(void)
{
    TIMER *const timer = &g_Player.shots.fire_timer;
    if (timer->current < 0) {
        return;
    }
    const bool master_spark = g_Player.bomb.running
        && g_Session->run.character == CHARACTER_MARISA
        && g_Session->run.shot_type == SHOT_TYPE_B;
    if (Timer_HasTicked(timer) && !master_spark) {
        M_FireShots(timer->current);
    }
    Timer_Tick(timer);
    if (timer->current >= M_FIRE_FRAMES || g_Player.state.value == PLAYER_DYING
        || g_Player.state.value == PLAYER_RESPAWNING) {
        Timer_Set(timer, -1);
    }
}

void Player_UpdateShots(void)
{
    for (int32_t i = 0; i < PLAYER_LASER_COUNT; i++) {
        TIMER *const timer = &g_Player.shots.laser_timers[i];
        if (timer->current != 0) {
            timer->current -= 1;
        }
    }
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &g_Player.shots.bullets[i];
        if (bullet->state == PLAYER_BULLET_FREE) {
            continue;
        }
        switch (bullet->type) {
        case PLAYER_BULLET_HOMING:
            if (bullet->state == PLAYER_BULLET_FLYING) {
                M_Home(bullet);
            }
            break;
        case PLAYER_BULLET_RISING:
            if (bullet->state == PLAYER_BULLET_FLYING) {
                bullet->velocity.y -= 0.3f;
            }
            break;
        case PLAYER_BULLET_LASER:
            M_HoldLaser(bullet);
            break;
        default:
            break;
        }
        bullet->pos.x += bullet->velocity.x;
        bullet->pos.y += bullet->velocity.y;
        bullet->vm.pos = bullet->pos;
        // A shot freed here still runs its script and timer this frame.
        if (bullet->type != PLAYER_BULLET_LASER
            && !GameManager_IsInPlayArea(
                bullet->pos.x, bullet->pos.y, bullet->vm.sprite_data->width,
                bullet->vm.sprite_data->height)) {
            bullet->state = PLAYER_BULLET_FREE;
        }
        if (Anm_Step(&bullet->vm)) {
            bullet->state = PLAYER_BULLET_FREE;
        }
        Timer_Tick(&bullet->timer);
    }
}

void Player_DrawShots(const PLAYER_BULLET_STATE state)
{
    ANM_DRAW draw = GameManager_GetDrawContext();
    draw.interpolate = true;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &g_Player.shots.bullets[i];
        if (bullet->state != state) {
            continue;
        }
        if (bullet->vm.auto_rotate != 0) {
            bullet->vm.rotation.z =
                1.5707964f - Angle_AddNormalize(bullet->angle, 3.1415927f);
        }
        if (state == PLAYER_BULLET_HIT) {
            bullet->vm.pos.z = 0.4f;
        }
        Anm_Draw3DRounded(&bullet->vm, &draw);
    }
}

int32_t Player_CalcDamage(
    const VEC3 pos, const VEC3 size, bool *const hit_by_bomb)
{
    int32_t damage = 0;
    VEC3 enemy_min;
    VEC3 enemy_max;
    M_Box(pos, size, &enemy_min, &enemy_max);
    *hit_by_bomb = false;
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        PLAYER_BULLET *const bullet = &g_Player.shots.bullets[i];
        if (bullet->state == PLAYER_BULLET_FREE
            || (bullet->state != PLAYER_BULLET_FLYING
                && bullet->type != PLAYER_BULLET_RISING)) {
            continue;
        }
        VEC3 min;
        VEC3 max;
        M_Box(bullet->pos, bullet->size, &min, &max);
        if (!M_Overlap(min, max, enemy_min, enemy_max)) {
            continue;
        }
        if (!g_Player.bomb.running) {
            damage += bullet->damage;
        } else {
            damage += bullet->damage / 3 != 0 ? bullet->damage / 3 : 1;
        }
        if (bullet->type == PLAYER_BULLET_RISING) {
            M_Weaken(bullet);
        }
        if (bullet->type != PLAYER_BULLET_LASER) {
            if (bullet->state == PLAYER_BULLET_FLYING) {
                Anm_StartScript(
                    &bullet->vm, bullet->vm.script_index + M_SCRIPT_HIT_OFFSET);
                Effect_Spawn(M_EFFECT_SHOT_HIT, bullet->pos, 1, COLOR_WHITE);
                bullet->pos.z = 0.1f;
            }
            bullet->state = PLAYER_BULLET_HIT;
            bullet->velocity.x /= 8.0f;
            bullet->velocity.y /= 8.0f;
        } else {
            g_Player.shots.hit_counter++;
            if (g_Player.shots.hit_counter % 8 == 0) {
                VEC3 at = pos;
                at.x = bullet->pos.x;
                Effect_Spawn(M_EFFECT_SHOT_HIT, at, 1, COLOR_WHITE);
            }
        }
    }
    for (int32_t i = 0; i < PLAYER_BOMB_HIT_COUNT; i++) {
        PLAYER_BOMB_HIT *const hit = &g_Player.bomb.hits[i];
        if (hit->size.x <= 0.0f) {
            continue;
        }
        VEC3 min;
        VEC3 max;
        M_Box(hit->pos, hit->size, &min, &max);
        if (!M_Overlap(min, max, enemy_min, enemy_max)) {
            continue;
        }
        damage += hit->damage;
        hit->damage_dealt += hit->damage;
        g_Player.shots.hit_counter++;
        if (g_Player.shots.hit_counter % 4 == 0) {
            Effect_Spawn(EFFECT_BOMB_SPARK, pos, 1, COLOR_WHITE);
        }
        if (g_Player.bomb.running) {
            *hit_by_bomb = true;
        }
    }
    return damage;
}
