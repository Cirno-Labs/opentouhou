#include "th10/bullet_pool.h"
#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/laser_pool.h"
#include "th10/player.h"
#include "th10/session.h"

#include "core/base/assert.h"
#include "core/math/x87.h"

// The difficulties that pick an operand of the _DIFFICULTY opcodes; Extra
// takes Lunatic's.
#define M_DIFFICULTY_OPERANDS 4
// The rank from which the _RANK_3 opcodes take their last operands, and
// below whose negative their first.
#define M_RANK_HIGH 0x200

// Returns the shooter that operand 0 names.
static BULLET_SHOOTER *M_Shooter(ENEMY *const enemy, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_SHOOTER_COUNT);
    return &enemy->shooters[index];
}

// Returns the operand of the difficulty among the four from first.
static int32_t M_DifficultyOperand(const int32_t first)
{
    const int32_t difficulty = g_Session->run.difficulty;
    if (difficulty < M_DIFFICULTY_OPERANDS - 1) {
        return first + difficulty;
    }
    return first + M_DIFFICULTY_OPERANDS - 1;
}

// Fires only at a player at least operand 0 away; 0 lifts the limit.
ECL_STEP EnemyEcl_SetShotRange(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const float range = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->shot_range_squared = range * range;
    return ECL_STEP_NEXT;
}

// Resets the shooter (BulletPool_ResetShooter) and its offset.
ECL_STEP EnemyEcl_ResetShooter(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_SHOOTER_COUNT);
    BulletPool_ResetShooter(&enemy->shooters[index]);
    enemy->shot_offsets[index] = (VEC2) {};
    return ECL_STEP_NEXT;
}

// Fires the shooter from the enemy plus its offset, unless the player is
// within the shot range.
ECL_STEP EnemyEcl_Fire(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_SHOOTER_COUNT);
    BULLET_SHOOTER *const shooter = &enemy->shooters[index];
    shooter->pos.x = enemy->shot_offsets[index].x + enemy->final.pos.x;
    shooter->pos.y = enemy->shot_offsets[index].y + enemy->final.pos.y;
    shooter->pos.z = enemy->final.pos.z;
    if (enemy->shot_range_squared != 0.0f) {
        const VEC3 player = g_Player->pos;
        const float dx = player.x - shooter->pos.x;
        const float dy = player.y - shooter->pos.y;
        if (!(enemy->shot_range_squared <= dx * dx + dy * dy)) {
            return ECL_STEP_NEXT;
        }
    }
    BulletPool_FirePattern(shooter);
    return ECL_STEP_NEXT;
}

// Sets the shooter's bullet type and color, operands 1 and 2.
ECL_STEP EnemyEcl_SetShotType(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    shooter->type = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    shooter->color = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

// Sets the shooter's offset from the enemy, operands 1 and 2.
ECL_STEP EnemyEcl_SetShotOffset(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_SHOOTER_COUNT);
    enemy->shot_offsets[index].x = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->shot_offsets[index].y = EnemyEcl_GetFloatArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

// Sets the shooter's two angles, or with SET_SHOT_SPEED its two speeds, to
// operands 1 and 2.
ECL_STEP EnemyEcl_SetShotPair(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const float first = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float second = EnemyEcl_GetFloatArg(enemy, instr, 2);
    if (instr->opcode == ECL_OP_SET_SHOT_ANGLE) {
        shooter->angle1 = first;
        shooter->angle2 = second;
    } else {
        shooter->speed1 = first;
        shooter->speed2 = second;
    }
    return ECL_STEP_NEXT;
}

// Sets the shooter's columns and rows, operands 1 and 2.
ECL_STEP EnemyEcl_SetShotCount(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    shooter->columns = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    shooter->rows = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

// Sets the shooter's BULLET_AIM, operand 1.
ECL_STEP EnemyEcl_SetShotAim(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    shooter->aim = (BULLET_AIM)(int16_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

// Sets the shooter's sound, operand 1, and its bullets', operand 2.
ECL_STEP EnemyEcl_SetShotSound(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    shooter->sound = EnemyEcl_GetIntArg(enemy, instr, 1);
    shooter->bullet_sound = EnemyEcl_GetIntArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

// Sets command operand 1 of the shooter: whether it is concurrent, the
// flag, frames and count from operands 2 to 5, and the two args from 6
// and 7.
ECL_STEP EnemyEcl_SetShotEx(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 1);
    ASSERT(index >= 0 && index < BULLET_COMMAND_COUNT);
    BULLET_COMMAND *const command = &shooter->commands[index];
    command->concurrent = EnemyEcl_GetIntArg(enemy, instr, 2);
    command->flag = (uint32_t)EnemyEcl_GetIntArg(enemy, instr, 3);
    command->frames = EnemyEcl_GetIntArg(enemy, instr, 4);
    command->count = EnemyEcl_GetIntArg(enemy, instr, 5);
    command->args[0] = EnemyEcl_GetFloatArg(enemy, instr, 6);
    command->args[1] = EnemyEcl_GetFloatArg(enemy, instr, 7);
    return ECL_STEP_NEXT;
}

// Frees the bullets in the clear rectangle and cancels every laser, both
// into items.
ECL_STEP EnemyEcl_ClearAll(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BulletPool_ClearRectToItems();
    LaserPool_CancelAllToItems();
    return ECL_STEP_NEXT;
}

// Copies shooter operand 1 over shooter operand 0, without the offset.
ECL_STEP EnemyEcl_CopyShooter(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const int32_t source = EnemyEcl_GetIntArg(enemy, instr, 1);
    ASSERT(source >= 0 && source < ENEMY_SHOOTER_COUNT);
    *shooter = enemy->shooters[source];
    return ECL_STEP_NEXT;
}

// Cancels the bullets within operand 0 of the enemy and cuts the laser
// pieces there, into items with CLEAR_RADIUS_TO_ITEMS.
ECL_STEP EnemyEcl_ClearRadius(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const float radius = EnemyEcl_GetFloatArg(enemy, instr, 0);
    if (instr->opcode == ECL_OP_CLEAR_RADIUS_TO_ITEMS) {
        BulletPool_ClearCircleToItems(enemy->final.pos, radius);
        LaserPool_CutCircleToItems(enemy->final.pos, radius);
    } else {
        BulletPool_ClearCircle(enemy->final.pos, radius);
        LaserPool_CutCircle(enemy->final.pos, radius);
    }
    return ECL_STEP_NEXT;
}

// Stores in float variable operand 0 the angle from operands 1 and 2 to
// the player.
ECL_STEP EnemyEcl_AngleToPlayer(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const VEC3 player = g_Player->pos;
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 2);
    *EnemyEcl_GetFloatVar(enemy, instr, 0) =
        X87_Atan2(player.y - y, player.x - x);
    return ECL_STEP_NEXT;
}

// Sets the shooter's speeds to the operands of the difficulty among 1 to
// 4 and among 5 to 8.
ECL_STEP EnemyEcl_SetShotSpeedByDifficulty(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    shooter->speed1 =
        EnemyEcl_GetFloatArg(enemy, instr, M_DifficultyOperand(1));
    shooter->speed2 =
        EnemyEcl_GetFloatArg(enemy, instr, M_DifficultyOperand(5));
    return ECL_STEP_NEXT;
}

// Sets the shooter's columns and rows as SET_SHOT_SPEED_DIFFICULTY sets
// its speeds.
ECL_STEP EnemyEcl_SetShotCountByDifficulty(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const int32_t columns =
        EnemyEcl_GetIntArg(enemy, instr, M_DifficultyOperand(1));
    const int32_t rows =
        EnemyEcl_GetIntArg(enemy, instr, M_DifficultyOperand(5));
    shooter->columns = (int16_t)columns;
    shooter->rows = (int16_t)rows;
    return ECL_STEP_NEXT;
}

// Returns the first of the pair of operands that rank picks, from operand
// 1 up, two by two: the last pair from rank 600 up, then those from 200,
// from -200 and from -600.
static int32_t M_RankPair5(void)
{
    const int32_t rank = g_Session->rank;
    if (rank >= 600) {
        return 9;
    }
    if (rank >= 200) {
        return 7;
    }
    if (rank >= -200) {
        return 5;
    }
    return rank >= -600 ? 3 : 1;
}

// Sets the shooter's speeds to operands 5 and 6 from rank 512 up, 3 and 4
// from -512 and 1 and 2 below.
ECL_STEP EnemyEcl_SetShotSpeedByRank3(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const int32_t rank = g_Session->rank;
    int32_t first = 1;
    if (rank >= M_RANK_HIGH) {
        first = 5;
    } else if (rank >= -M_RANK_HIGH) {
        first = 3;
    }
    shooter->speed1 = EnemyEcl_GetFloatArg(enemy, instr, first);
    shooter->speed2 = EnemyEcl_GetFloatArg(enemy, instr, first + 1);
    return ECL_STEP_NEXT;
}

// Sets the shooter's speeds to the pair of operands that M_RankPair5 picks.
ECL_STEP EnemyEcl_SetShotSpeedByRank5(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const int32_t first = M_RankPair5();
    shooter->speed1 = EnemyEcl_GetFloatArg(enemy, instr, first);
    shooter->speed2 = EnemyEcl_GetFloatArg(enemy, instr, first + 1);
    return ECL_STEP_NEXT;
}

// Sets the shooter's speeds by rank between operands 1 and 2, at rank
// -1024, and 3 and 4, at rank 1024.
ECL_STEP EnemyEcl_SetShotSpeedByRankLerp(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const float low1 = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float low2 = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float high1 = EnemyEcl_GetFloatArg(enemy, instr, 3);
    const float high2 = EnemyEcl_GetFloatArg(enemy, instr, 4);
    shooter->speed1 = EnemyEcl_LerpRankFloat(low1, high1);
    shooter->speed2 = EnemyEcl_LerpRankFloat(low2, high2);
    return ECL_STEP_NEXT;
}

// Sets the shooter's columns and rows to operands 1 and 2 at a rank below
// -512, 3 and 4 below 512, and 5 and 6 from there.
ECL_STEP EnemyEcl_SetShotCountByRank3(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const int32_t rank = g_Session->rank;
    int32_t first = 1;
    if (rank >= M_RANK_HIGH) {
        first = 5;
    } else if (rank >= -M_RANK_HIGH) {
        first = 3;
    }
    shooter->columns = (int16_t)EnemyEcl_GetIntArg(enemy, instr, first);
    shooter->rows = (int16_t)EnemyEcl_GetIntArg(enemy, instr, first + 1);
    return ECL_STEP_NEXT;
}

// Sets the shooter's columns and rows to the pair of operands that
// M_RankPair5 picks.
ECL_STEP EnemyEcl_SetShotCountByRank5(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const int32_t first = M_RankPair5();
    shooter->columns = (int16_t)EnemyEcl_GetIntArg(enemy, instr, first);
    shooter->rows = (int16_t)EnemyEcl_GetIntArg(enemy, instr, first + 1);
    return ECL_STEP_NEXT;
}

// Sets the shooter's columns and rows by rank between operands 1 and 2, at
// rank -1024, and 3 and 4, at rank 1024.
ECL_STEP EnemyEcl_SetShotCountByRankLerp(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    BULLET_SHOOTER *const shooter = M_Shooter(enemy, instr);
    const int32_t low1 = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t low2 = EnemyEcl_GetIntArg(enemy, instr, 2);
    const int32_t high1 = EnemyEcl_GetIntArg(enemy, instr, 3);
    const int32_t high2 = EnemyEcl_GetIntArg(enemy, instr, 4);
    shooter->columns = (int16_t)EnemyEcl_LerpRank(low1, high1);
    shooter->rows = (int16_t)EnemyEcl_LerpRank(low2, high2);
    return ECL_STEP_NEXT;
}
