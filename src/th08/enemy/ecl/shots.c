#include "th08/bullet_pool.h"
#include "th08/enemy/ecl/vars.h"
#include "th08/enemy/pool.h"
#include "th08/player.h"
#include "th08/session.h"

#define M_MIN_SPEED 0.3f
#define M_ONLY_YOUKAI 0x8000
#define M_ONLY_HUMAN 0x10000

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
