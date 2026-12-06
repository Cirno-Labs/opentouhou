#include "th07/bullet.h"
#include "th07/enemy/ecl/vars.h"
#include "th07/enemy/manager.h"
#include "th07/item.h"
#include "th07/player.h"

#include "core/base/assert.h"
#include "stg/angle.h"
#include "stg/random.h"

#include <string.h>

static LASER **M_GetLaser(ENEMY *const enemy, const int32_t index)
{
    ASSERT(index >= 0 && index < ENEMY_LASER_COUNT);
    return &enemy->shots.lasers[index];
}

ECL_STEP EnemyEcl_Fire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (enemy->life <= 0) {
        return ECL_STEP_NEXT;
    }
    BULLET_SHOOTER *const shooter = &enemy->shots.shooter;
    shooter->type = (int16_t)EnemyEcl_GetIntOperand(
        enemy, instr, EnemyEcl_GetArgShort(instr, 0), 1);
    shooter->aim = (BULLET_AIM)(instr->opcode - ECL_OP_FIRE_FAN_AT_PLAYER);
    shooter->columns =
        (int16_t)EnemyEcl_GetIntOperand(enemy, instr, instr->args[1].i, 4);
    shooter->rows =
        (int16_t)EnemyEcl_GetIntOperand(enemy, instr, instr->args[2].i, 8);
    shooter->pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    shooter->angle1 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[5].f, 0x40);
    shooter->speed1 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[3].f, 0x10);
    shooter->angle2 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[6].f, 0x80);
    shooter->speed2 =
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[4].f, 0x20);
    if (g_Enemies->spell_card.state == ENEMY_SPELL_NONE) {
        shooter->columns = (int16_t)(shooter->columns
                                     + EnemyEcl_LerpRank(
                                         enemy->shots.rank_columns_low,
                                         enemy->shots.rank_columns_high));
        if (shooter->columns <= 0) {
            shooter->columns = 1;
        }
        shooter->rows = (int16_t)(shooter->rows
                                  + EnemyEcl_LerpRank(
                                      enemy->shots.rank_rows_low,
                                      enemy->shots.rank_rows_high));
        if (shooter->rows <= 0) {
            shooter->rows = 1;
        }
        if (shooter->speed1 != 0.0f) {
            shooter->speed1 += EnemyEcl_LerpRankFloat(
                enemy->shots.rank_speed_low, enemy->shots.rank_speed_high);
            if (shooter->speed1 < 0.3f) {
                shooter->speed1 = 0.3f;
            }
        }
        shooter->speed2 +=
            EnemyEcl_LerpRankFloat(
                enemy->shots.rank_speed_low, enemy->shots.rank_speed_high)
            / 2.0f;
        if (shooter->speed2 < 0.3f) {
            shooter->speed2 = 0.3f;
        }
    }
    shooter->flags = instr->args[7].i;
    shooter->color = (int16_t)EnemyEcl_GetIntOperand(
        enemy, instr, EnemyEcl_GetArgShort(instr, 1), 2);
    if (!enemy->flags.hold_fire) {
        Bullet_FirePattern(shooter);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SpawnLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BULLET_SHOOTER *const shooter = &enemy->shots.laser_shooter;
    shooter->pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    shooter->type = EnemyEcl_GetArgShort(instr, 0);
    shooter->color = (int16_t)EnemyEcl_GetIntOperand(
        enemy, instr, EnemyEcl_GetArgShort(instr, 1), 2);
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
    shooter->laser.width = instr->args[6].f;
    shooter->laser.start_frames = instr->args[7].i;
    shooter->laser.firing_frames = instr->args[8].i;
    shooter->laser.end_frames = instr->args[9].i;
    shooter->laser.hit_start_frame = instr->args[10].i;
    shooter->laser.end_hit_frames = instr->args[11].i;
    shooter->flags = instr->args[12].i;
    shooter->aim = instr->opcode == ECL_OP_LASER_AT_PLAYER
        ? BULLET_AIM_FAN_AT_PLAYER
        : BULLET_AIM_FAN;
    *M_GetLaser(enemy, enemy->shots.laser_index) = Bullet_SpawnLaser(shooter);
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

ECL_STEP EnemyEcl_SetInterval(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t interval = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->shots.interval = interval;
    if (interval == 0) {
        return ECL_STEP_NEXT;
    }
    enemy->shots.interval += EnemyEcl_LerpRank(interval / 5, -interval / 5);
    Timer_Set(
        &enemy->shots.timer,
        instr->opcode == ECL_OP_SET_INTERVAL
            ? 0
            : (int32_t)Random_U32InRange((uint32_t)enemy->shots.interval));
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

ECL_STEP EnemyEcl_FireAgain(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.shooter.pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    Bullet_FirePattern(&enemy->shots.shooter);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotOffset(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.offset.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->shots.offset.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->shots.offset.z = EnemyEcl_GetFloatArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBullets(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const BULLET_DROPS drops = Bullet_ClearAllToItems();
    Item_SpawnDrops(drops.drops, drops.count);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DeleteBullets(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Bullet_ClearAll();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBulletsInCircle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const BULLET_DROPS drops = Bullet_ClearCircleToItems(
        enemy->move.pos, EnemyEcl_GetFloatArg(enemy, instr, 0));
    Item_SpawnDrops(drops.drops, drops.count);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotSound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetIntArg(enemy, instr, 0) >= 0) {
        enemy->shots.shooter.sound = EnemyEcl_GetIntArg(enemy, instr, 0);
        enemy->shots.shooter.flags |= BULLET_FLAG_SOUND;
    } else {
        enemy->shots.shooter.flags &= ~BULLET_FLAG_SOUND;
    }
    enemy->shots.shooter.bullet_sound = EnemyEcl_GetIntArg(enemy, instr, 1);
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

ECL_STEP EnemyEcl_MoveLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser =
        *M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser != nullptr) {
        laser->pos.x =
            EnemyEcl_GetFloatArg(enemy, instr, 1) + enemy->move.pos.x;
        laser->pos.y =
            EnemyEcl_GetFloatArg(enemy, instr, 2) + enemy->move.pos.y;
        laser->pos.z =
            EnemyEcl_GetFloatArg(enemy, instr, 3) + enemy->move.pos.z;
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

ECL_STEP EnemyEcl_TestLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // Nothing reads the result of the test.
    M_GetLaser(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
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
