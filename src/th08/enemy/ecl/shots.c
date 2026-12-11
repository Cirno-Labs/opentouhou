#include "th08/bullet_pool.h"
#include "th08/enemy/ecl/vars.h"
#include "th08/enemy/pool.h"
#include "th08/player.h"
#include "th08/session.h"

#include "core/base/assert.h"
#include "stg/angle.h"
#include "stg/random.h"

#include <string.h>

#define M_MIN_SPEED 0.3f
#define M_ONLY_YOUKAI 0x8000
#define M_ONLY_HUMAN 0x10000
#define M_LASER_ACTIVE_VAR 2

static LASER **M_GetLaser(ENEMY *const enemy, const int32_t index)
{
    ASSERT(index >= 0 && index < ENEMY_LASER_COUNT);
    return &enemy->shots.lasers[index];
}

void EnemyEcl_FireShot(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t flags = instr->args[7].i;
    if (((flags & M_ONLY_YOUKAI) != 0 && !enemy->flags.youkai)
        || ((flags & M_ONLY_HUMAN) != 0 && enemy->flags.youkai)) {
        return;
    }
    const float dx = enemy->move.abs_pos.x - g_Player->pos.x;
    const float dy = enemy->move.abs_pos.y - g_Player->pos.y;
    if (enemy->shots.min_distance_sq > 0.0f
        && dx * dx + dy * dy < enemy->shots.min_distance_sq) {
        return;
    }
    BULLET_SHOOTER *const shooter = &enemy->shots.shooter;
    shooter->pos = Vec3_Add(enemy->move.abs_pos, enemy->shots.offset);
    const int16_t type = EnemyEcl_GetArgShort(instr, 0);
    shooter->type = (int16_t)EnemyEcl_GetIntOperand(enemy, instr, type, 1);
    shooter->aim = (BULLET_AIM)(instr->opcode - ECL_OP_FIRE_FAN_AT_PLAYER);
    shooter->columns =
        (int16_t)EnemyEcl_GetIntOperand(enemy, instr, instr->args[1].i, 4);
    shooter->rows =
        (int16_t)EnemyEcl_GetIntOperand(enemy, instr, instr->args[2].i, 8);
    shooter->angle1 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[5].f, 0x40);
    shooter->speed1 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[3].f, 0x10);
    shooter->angle2 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[6].f, 0x80);
    shooter->speed2 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[4].f, 0x20);
    if (!g_Session->fight.spell_card) {
        const int32_t extra_columns = EnemyEcl_LerpRank(
            enemy->shots.rank_columns_low, enemy->shots.rank_columns_high);
        shooter->columns = (int16_t)(shooter->columns + extra_columns);
        if (shooter->columns <= 0) {
            shooter->columns = 1;
        }
        const int32_t extra_rows = EnemyEcl_LerpRank(
            enemy->shots.rank_rows_low, enemy->shots.rank_rows_high);
        shooter->rows = (int16_t)(shooter->rows + extra_rows);
        if (shooter->rows <= 0) {
            shooter->rows = 1;
        }
        const float low = enemy->shots.rank_speed_low;
        const float high = enemy->shots.rank_speed_high;
        if (shooter->speed1 != 0.0f) {
            shooter->speed1 += EnemyEcl_LerpRankFloat(low, high);
            if (shooter->speed1 < M_MIN_SPEED) {
                shooter->speed1 = M_MIN_SPEED;
            }
        }
        shooter->speed2 += EnemyEcl_LerpRankFloat(low, high) / 2.0f;
        if (shooter->speed2 < M_MIN_SPEED) {
            shooter->speed2 = M_MIN_SPEED;
        }
    }
    shooter->flags = flags;
    const int16_t color = EnemyEcl_GetArgShort(instr, 1);
    shooter->color = (int16_t)EnemyEcl_GetIntOperand(enemy, instr, color, 2);
    BulletPool_FirePattern(shooter);
}

// Fires instr from a living enemy, or keeps it for the interval under
// hold_fire.
ECL_STEP EnemyEcl_Fire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (enemy->life <= 0) {
        return ECL_STEP_NEXT;
    }
    if (enemy->flags.hold_fire) {
        enemy->shots.fire_instr = *instr;
        return ECL_STEP_NEXT;
    }
    EnemyEcl_FireShot(enemy, instr);
    return ECL_STEP_NEXT;
}

// Sets the interval, shortened by a fifth at the top rank and lengthened
// by a fifth at rank 0, with the timer at 0 or, for opcode 106, at a
// random point of it.
ECL_STEP EnemyEcl_SetInterval(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t interval = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->shots.interval = interval;
    if (interval == 0) {
        return ECL_STEP_NEXT;
    }
    enemy->shots.interval += EnemyEcl_LerpRank(interval / 5, -interval / 5);
    int32_t start = 0;
    if (instr->opcode == ECL_OP_SET_INTERVAL_RANDOM) {
        start = (int32_t)Random_U32InRange((uint32_t)enemy->shots.interval);
    }
    Timer_Set(&enemy->shots.timer, start);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_HoldFire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hold_fire = true;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ReleaseFire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.hold_fire = false;
    return ECL_STEP_NEXT;
}

// Fires the shooter again from pos, not abs_pos, as the original does.
ECL_STEP EnemyEcl_FireAgain(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.shooter.pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    BulletPool_FirePattern(&enemy->shots.shooter);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotOffset(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.offset.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->shots.offset.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->shots.offset.z = 0.0f;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotCommand(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < BULLET_COMMAND_COUNT);
    BULLET_COMMAND *const command = &enemy->shots.shooter.commands[index];
    command->flag = (uint32_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    command->concurrent = EnemyEcl_GetIntArg(enemy, instr, 2) != 0;
    command->frames = EnemyEcl_GetIntArg(enemy, instr, 3);
    command->count = EnemyEcl_GetIntArg(enemy, instr, 4);
    command->args[0] = EnemyEcl_GetFloatArg(enemy, instr, 5);
    command->args[1] = EnemyEcl_GetFloatArg(enemy, instr, 6);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBullets(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BulletPool_ClearAllToItems();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DeleteBullets(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BulletPool_ClearAll();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBulletsInCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BulletPool_ClearCircleToItems(
        enemy->move.abs_pos, EnemyEcl_GetFloatArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Posts word 0 as the shooter's sound, or none when it is negative, and
// word 1 as the sound of its bullets.
ECL_STEP EnemyEcl_SetShotSound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BULLET_SHOOTER *const shooter = &enemy->shots.shooter;
    if (EnemyEcl_GetIntArg(enemy, instr, 0) >= 0) {
        shooter->sound = EnemyEcl_GetIntArg(enemy, instr, 0);
        shooter->flags |= BULLET_FLAG_SOUND;
    } else {
        shooter->flags &= ~BULLET_FLAG_SOUND;
    }
    shooter->bullet_sound = EnemyEcl_GetIntArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetRankGrowth(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.rank_speed_low = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->shots.rank_speed_high = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->shots.rank_columns_low =
        (int16_t)EnemyEcl_GetIntArg(enemy, instr, 2);
    enemy->shots.rank_columns_high =
        (int16_t)EnemyEcl_GetIntArg(enemy, instr, 3);
    enemy->shots.rank_rows_low = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 4);
    enemy->shots.rank_rows_high = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 5);
    return ECL_STEP_NEXT;
}

// Sets the player's least distance from the enemy for its shots to fire.
ECL_STEP EnemyEcl_SetMinShotDistance(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float distance = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->shots.min_distance_sq = distance * distance;
    return ECL_STEP_NEXT;
}

// Spawns a laser into the slot of laser_index. The type is word 0's low
// half as it is; words 10 to 12 are never variables.
ECL_STEP EnemyEcl_SpawnLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BULLET_SHOOTER *const shooter = &enemy->shots.laser_shooter;
    shooter->pos = Vec3_Add(enemy->move.abs_pos, enemy->shots.offset);
    shooter->type = EnemyEcl_GetArgShort(instr, 0);
    const int16_t color = EnemyEcl_GetArgShort(instr, 1);
    shooter->color = (int16_t)EnemyEcl_GetIntOperand(enemy, instr, color, 2);
    shooter->angle1 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[1].f, 4);
    shooter->speed1 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[2].f, 8);
    shooter->laser.start_offset =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[3].f, 0x10);
    shooter->laser.end_offset =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[4].f, 0x20);
    shooter->laser.max_length =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[5].f, 0x40);
    shooter->laser.width =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[6].f, 0x80);
    shooter->laser.start_frames =
        EnemyEcl_GetIntOperand(enemy, instr, instr->args[7].i, 0x100);
    shooter->laser.firing_frames =
        EnemyEcl_GetIntOperand(enemy, instr, instr->args[8].i, 0x200);
    shooter->laser.end_frames =
        EnemyEcl_GetIntOperand(enemy, instr, instr->args[9].i, 0x400);
    shooter->laser.hit_start_frame = instr->args[10].i;
    shooter->laser.end_hit_frames = instr->args[11].i;
    shooter->flags = instr->args[12].i;
    shooter->aim = BULLET_AIM_FAN;
    if (instr->opcode == ECL_OP_LASER_AT_PLAYER) {
        shooter->aim = BULLET_AIM_FAN_AT_PLAYER;
    }
    *M_GetLaser(enemy, enemy->shots.laser_index) =
        BulletPool_SpawnLaser(shooter);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLaserIndex(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.laser_index = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ForgetLasers(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    memset(enemy->shots.lasers, 0, sizeof(enemy->shots.lasers));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_TurnLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr) {
        laser->angle = Angle_AddNormalize(
            laser->angle, EnemyEcl_GetFloatArg(enemy, instr, 1));
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLaserAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr) {
        laser->angle = EnemyEcl_GetFloatArg(enemy, instr, 1);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AimLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr) {
        laser->angle = Player_GetAngleFrom(laser->pos)
            + EnemyEcl_GetFloatArg(enemy, instr, 1);
    }
    return ECL_STEP_NEXT;
}

// Moves a laser to words 1 to 3 from abs_pos.
ECL_STEP EnemyEcl_MoveLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr) {
        const VEC3 *const base = &enemy->move.abs_pos;
        laser->pos.x = EnemyEcl_GetFloatArg(enemy, instr, 1) + base->x;
        laser->pos.y = EnemyEcl_GetFloatArg(enemy, instr, 2) + base->y;
        laser->pos.z = EnemyEcl_GetFloatArg(enemy, instr, 3) + base->z;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_HideLaserOrigin(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr) {
        laser->hide_origin_while_starting =
            EnemyEcl_GetIntArg(enemy, instr, 1) != 0;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLaserLength(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr) {
        laser->max_length = EnemyEcl_GetFloatArg(enemy, instr, 1);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLaserOffsets(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr) {
        laser->start_offset = EnemyEcl_GetFloatArg(enemy, instr, 1);
        laser->end_offset = EnemyEcl_GetFloatArg(enemy, instr, 2);
    }
    return ECL_STEP_NEXT;
}

// Sets ints2[2] of the running context to whether a laser is active.
ECL_STEP EnemyEcl_TestLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    const bool active = laser != nullptr && laser->active;
    enemy->script.current->vars.ints2[M_LASER_ACTIVE_VAR] = active ? 1 : 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_EndLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr && laser->active && laser->state < LASER_ENDING) {
        laser->state = LASER_ENDING;
        Timer_Set(&laser->timer, 0);
        laser->width = laser->shown_width;
    }
    return ECL_STEP_NEXT;
}
