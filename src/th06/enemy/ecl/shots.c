#include "th06/bullet.h"
#include "th06/enemy/ecl/vars.h"
#include "th06/enemy/manager.h"
#include "th06/item.h"
#include "th06/player.h"

#include "core/base/assert.h"
#include "stg/angle.h"
#include "stg/random.h"

static LASER *M_GetLaser(const ENEMY *const enemy, const int32_t index)
{
    ASSERT(index >= 0 && index < ENEMY_LASER_COUNT);
    return enemy->shots.lasers[index];
}

ECL_STEP EnemyEcl_Fire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    BULLET_SHOOTER *const shooter = &enemy->shots.shooter;
    shooter->type = EnemyEcl_GetArgShort(instr, 0);
    shooter->aim = (BULLET_AIM)(instr->opcode - ECL_OP_FIRE_FAN_AT_PLAYER);
    shooter->columns = (int16_t)EnemyEcl_GetIntOperand(enemy, &instr->args[1]);
    shooter->columns = (int16_t)(shooter->columns
                                 + EnemyEcl_LerpRank(
                                     enemy->shots.rank_columns_low,
                                     enemy->shots.rank_columns_high));
    if (shooter->columns <= 0) {
        shooter->columns = 1;
    }
    shooter->rows = (int16_t)EnemyEcl_GetIntOperand(enemy, &instr->args[2]);
    shooter->rows =
        (int16_t)(shooter->rows
                  + EnemyEcl_LerpRank(
                      enemy->shots.rank_rows_low, enemy->shots.rank_rows_high));
    if (shooter->rows <= 0) {
        shooter->rows = 1;
    }
    shooter->pos = Vec3_Add(enemy->move.pos, enemy->shots.offset);
    shooter->angle1 = EnemyEcl_GetFloatOperand(enemy, &instr->args[5]);
    shooter->angle1 = Angle_AddNormalize(shooter->angle1, 0.0f);
    shooter->speed1 = EnemyEcl_GetFloatOperand(enemy, &instr->args[3]);
    if (shooter->speed1 != 0.0f) {
        shooter->speed1 += EnemyEcl_LerpRankFloat(
            enemy->shots.rank_speed_low, enemy->shots.rank_speed_high);
        if (shooter->speed1 < 0.3f) {
            shooter->speed1 = 0.3f;
        }
    }
    shooter->angle2 = EnemyEcl_GetFloatOperand(enemy, &instr->args[6]);
    shooter->speed2 = EnemyEcl_GetFloatOperand(enemy, &instr->args[4]);
    shooter->speed2 +=
        EnemyEcl_LerpRankFloat(
            enemy->shots.rank_speed_low, enemy->shots.rank_speed_high)
        / 2.0f;
    if (shooter->speed2 < 0.3f) {
        shooter->speed2 = 0.3f;
    }
    shooter->flags = instr->args[7];
    int32_t color = EnemyEcl_GetArgShort(instr, 1);
    shooter->color = (int16_t)EnemyEcl_GetIntOperand(enemy, &color);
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
    shooter->color = EnemyEcl_GetArgShort(instr, 1);
    shooter->angle1 = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    shooter->speed1 = EnemyEcl_GetFloatOperand(enemy, &instr->args[2]);
    shooter->ex_floats[0] = EnemyEcl_GetFloatOperand(enemy, &instr->args[3]);
    shooter->ex_floats[1] = EnemyEcl_GetFloatOperand(enemy, &instr->args[4]);
    shooter->ex_floats[2] = EnemyEcl_GetFloatOperand(enemy, &instr->args[5]);
    shooter->ex_floats[3] = EnemyEcl_GetArgFloat(instr, 6);
    shooter->ex_ints[0] = instr->args[7];
    shooter->ex_ints[1] = instr->args[8];
    shooter->ex_ints[2] = instr->args[9];
    shooter->ex_ints[3] = instr->args[10];
    shooter->laser_end_hit_frames = (uint32_t)instr->args[11];
    shooter->flags = instr->args[12];
    shooter->aim = instr->opcode == ECL_OP_LASER_AT_PLAYER
        ? BULLET_AIM_FAN_AT_PLAYER
        : BULLET_AIM_FAN;
    ASSERT(
        enemy->shots.laser_index >= 0
        && enemy->shots.laser_index < ENEMY_LASER_COUNT);
    enemy->shots.lasers[enemy->shots.laser_index] = Bullet_SpawnLaser(shooter);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotExtras(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    for (int32_t i = 0; i < 4; i++) {
        enemy->shots.shooter.ex_ints[i] =
            EnemyEcl_GetIntOperand(enemy, &instr->args[i]);
    }
    for (int32_t i = 0; i < 4; i++) {
        enemy->shots.shooter.ex_floats[i] =
            EnemyEcl_GetFloatOperand(enemy, &instr->args[4 + i]);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInterval(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.interval = instr->args[0];
    enemy->shots.interval += EnemyEcl_LerpRank(
        enemy->shots.interval / 5, -enemy->shots.interval / 5);
    Timer_Set(&enemy->shots.timer, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetIntervalRandom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.interval = instr->args[0];
    enemy->shots.interval += EnemyEcl_LerpRank(
        enemy->shots.interval / 5, -enemy->shots.interval / 5);
    if (enemy->shots.interval != 0) {
        Timer_Set(
            &enemy->shots.timer,
            (int32_t)Random_U32InRange((uint32_t)enemy->shots.interval));
    }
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
    enemy->shots.offset.x = EnemyEcl_GetFloatOperand(enemy, &instr->args[0]);
    enemy->shots.offset.y = EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    enemy->shots.offset.z = EnemyEcl_GetFloatOperand(enemy, &instr->args[2]);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLaserIndex(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.laser_index = EnemyEcl_GetIntOperand(enemy, &instr->args[0]);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_TurnLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    if (laser != nullptr) {
        laser->angle =
            laser->angle + EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AimLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    if (laser != nullptr) {
        laser->angle = Player_GetAngleFrom(laser->pos)
            + EnemyEcl_GetFloatOperand(enemy, &instr->args[1]);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_MoveLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    if (laser != nullptr) {
        laser->pos = Vec3_Add(enemy->move.pos, EnemyEcl_GetArgVec3(instr, 1));
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_TestLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ECL_STATE *const state = &enemy->script.state;
    const LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    state->compare = laser != nullptr && laser->active ? 0 : 1;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_EndLaser(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    LASER *const laser = M_GetLaser(enemy, instr->args[0]);
    if (laser != nullptr && laser->active && laser->state < LASER_ENDING) {
        laser->state = LASER_ENDING;
        Timer_Set(&laser->timer, 0);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ForgetLasers(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    for (int32_t i = 0; i < ENEMY_LASER_COUNT; i++) {
        enemy->shots.lasers[i] = nullptr;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBullets(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const BULLET_DROPS drops = Bullet_ClearAllToItems();
    Item_SpawnDrops(drops.drops, drops.count);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotSound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (instr->args[0] >= 0) {
        enemy->shots.shooter.sound = instr->args[0];
        enemy->shots.shooter.flags |= BULLET_FLAG_SOUND;
    } else {
        enemy->shots.shooter.flags &= ~BULLET_FLAG_SOUND;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetRankGrowth(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->shots.rank_speed_low = EnemyEcl_GetArgFloat(instr, 0);
    enemy->shots.rank_speed_high = EnemyEcl_GetArgFloat(instr, 1);
    enemy->shots.rank_columns_low = (int16_t)instr->args[2];
    enemy->shots.rank_columns_high = (int16_t)instr->args[3];
    enemy->shots.rank_rows_low = (int16_t)instr->args[4];
    enemy->shots.rank_rows_high = (int16_t)instr->args[5];
    return ECL_STEP_NEXT;
}
