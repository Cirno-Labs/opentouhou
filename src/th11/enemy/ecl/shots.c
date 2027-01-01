#include "th11/enemy/ecl/host.h"
#include "th11/laser_pool.h"
#include "th11/session.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "core/math/x87.h"

// The rank from which the three-pair opcodes read their top pair.
#define M_RANK_3_HIGH 512
// The rank from which the five-pair opcodes read their top pair.
#define M_RANK_5_TOP 600
// The rank from which the five-pair opcodes read their second pair.
#define M_RANK_5_HIGH 200
// The rank from which the five-pair opcodes read their middle pair.
#define M_RANK_5_LOW (-200)
// The rank from which the five-pair opcodes read their fourth pair.
#define M_RANK_5_BOTTOM (-600)
// The offset that moves the lowest rank of a rank lerp to 0.
#define M_RANK_LERP_BASE 1024
// The rank span that a rank lerp scales to the 0-1 range.
#define M_RANK_LERP_RANGE 2048
// The origin x below which a shooter keeps firing from the enemy.
#define M_NO_ORIGIN_X (-990.0)

// The operands of the three rank pairs, from the top rank down.
#define M_PAIR3_TOP 5
#define M_PAIR3_MIDDLE 3
#define M_PAIR3_BOTTOM 1
// The operands of the five rank pairs, from the top rank down.
#define M_PAIR5_TOP 9
#define M_PAIR5_HIGH 7
#define M_PAIR5_MIDDLE 5
#define M_PAIR5_LOW 3
#define M_PAIR5_BOTTOM 1
// The operand of the first value of each difficulty's speed or count.
#define M_BY_DIFFICULTY_FIRST 1
// The operand of the second value of each difficulty's speed or count.
#define M_BY_DIFFICULTY_SECOND 5

static int32_t M_Integer(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetIntArg(&enemy->script, instr, n);
}

static float M_Real(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetFloatArg(&enemy->script, instr, n);
}

static int32_t M_Index(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t index = M_Integer(enemy, instr, 0);
    ASSERT(index >= 0 && index < ENEMY_SHOOTER_COUNT);
    return index;
}

static int32_t M_Difficulty(void)
{
    const int32_t difficulty = g_Session->run.difficulty;
    return difficulty < 3 ? difficulty : 3;
}

// Returns the operand of the speed or count pair that 0x1a6 and 0x1a9
// read at the current rank. The top pair runs from M_RANK_3_HIGH up, the
// middle one from minus it up, and the bottom one below.
static int32_t M_RankPair3(void)
{
    const int32_t rank = g_Session->rank;
    if (rank >= M_RANK_3_HIGH) {
        return M_PAIR3_TOP;
    }
    return rank >= -M_RANK_3_HIGH ? M_PAIR3_MIDDLE : M_PAIR3_BOTTOM;
}

// Returns the operand of the speed or count pair that 0x1a7 and 0x1aa
// read at the current rank.
static int32_t M_RankPair5(void)
{
    const int32_t rank = g_Session->rank;
    if (rank >= M_RANK_5_TOP) {
        return M_PAIR5_TOP;
    }
    if (rank >= M_RANK_5_HIGH) {
        return M_PAIR5_HIGH;
    }
    if (rank >= M_RANK_5_LOW) {
        return M_PAIR5_MIDDLE;
    }
    return rank >= M_RANK_5_BOTTOM ? M_PAIR5_LOW : M_PAIR5_BOTTOM;
}

static float M_LerpReal(const float lower, const float upper)
{
    const double rank = (double)g_Session->rank + M_RANK_LERP_BASE;
    const double step = ((double)upper - lower) * rank;
    return (float)(step * (1.0 / M_RANK_LERP_RANGE) + lower);
}

// Wraps the product in 32 bits as the original does.
static int32_t M_LerpInteger(const int32_t lower, const int32_t upper)
{
    const uint32_t rank = (uint32_t)g_Session->rank + M_RANK_LERP_BASE;
    const int32_t product = (int32_t)(((uint32_t)upper - lower) * rank);
    return product / M_RANK_LERP_RANGE + lower;
}

static void M_SetSpeeds(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t index,
    const int32_t first)
{
    BULLET_SHOOTER *const shooter = &enemy->shooters[index];
    shooter->speed1 = M_Real(enemy, instr, first);
    shooter->speed2 = M_Real(enemy, instr, first + 1);
}

static void M_SetCounts(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t index,
    const int32_t first)
{
    BULLET_SHOOTER *const shooter = &enemy->shooters[index];
    shooter->columns = (int16_t)M_Integer(enemy, instr, first);
    shooter->rows = (int16_t)M_Integer(enemy, instr, first + 1);
}

VEC3 EnemyEcl_ShotPos(const ENEMY *const enemy, const int32_t index)
{
    const VEC2 offset = enemy->shot_offsets[index];
    if (enemy->shot_origin_set[index]) {
        const VEC2 origin = enemy->shot_origins[index];
        return (VEC3) { offset.x + origin.x, offset.y + origin.y, 0.0f };
    }
    const VEC3 pos = enemy->final.pos;
    return (VEC3) { pos.x + offset.x, pos.y + offset.y, pos.z };
}

static void M_Fire(ENEMY *const enemy, const int32_t index)
{
    BULLET_SHOOTER *const shooter = &enemy->shooters[index];
    shooter->pos = EnemyEcl_ShotPos(enemy, index);
    BulletPool_SetSpawnDistanceSquared(enemy->shot_range_squared);
    BulletPool_FirePattern(shooter);
    BulletPool_SetSpawnDistanceSquared(0.0f);
}

static void M_SetCommand(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const int32_t index = M_Index(enemy, instr);
    const int32_t slot = M_Integer(enemy, instr, 1);
    ASSERT(slot >= 0 && slot < BULLET_COMMAND_COUNT);
    BULLET_COMMAND *const command = &enemy->shooters[index].commands[slot];
    command->concurrent = M_Integer(enemy, instr, 2);
    command->flag = (uint32_t)M_Integer(enemy, instr, 3);
    command->frames = M_Integer(enemy, instr, 4);
    command->count = M_Integer(enemy, instr, 5);
    command->args[0] = M_Real(enemy, instr, 6);
    command->args[1] = M_Real(enemy, instr, 7);
}

static void M_ClearRadius(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const float radius = M_Real(enemy, instr, 0);
    const VEC3 pos = enemy->final.pos;
    const bool items = instr->opcode == ECL_OP_CLEAR_RADIUS_TO_ITEMS
        || instr->opcode == ECL_OP_CLEAR_RADIUS_TO_ITEMS_BUT_COUNTDOWN;
    switch (instr->opcode) {
    case ECL_OP_CLEAR_RADIUS_TO_ITEMS:
        BulletPool_ClearCircleToItems(pos, radius);
        break;
    case ECL_OP_CLEAR_RADIUS:
        BulletPool_ClearCircle(pos, radius);
        break;
    case ECL_OP_CLEAR_RADIUS_TO_ITEMS_BUT_COUNTDOWN:
    case ECL_OP_CLEAR_RADIUS_BUT_COUNTDOWN:
        BulletPool_ClearCircleButCountdown(pos, radius, items);
        break;
    default:
        LOG_FATAL("0x%04x is not a radius clear", (uint16_t)instr->opcode);
    }
    // Enemies' items take the slots after the bullets' and before the
    // lasers'.
    EnemyPool_ClearCircle(pos, BulletPool_ClearRadius(radius), items);
    LaserPool_ClearCircle(pos, radius, items ? LASER_CLEAR_ITEMS : 0, true);
}

ECL_STEP EnemyEcl_ExecuteShot(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    switch (instr->opcode) {
    case ECL_OP_RESET_SHOOTER: {
        const int32_t index = M_Index(enemy, instr);
        BulletPool_ResetShooter(&enemy->shooters[index]);
        enemy->shot_offsets[index] = (VEC2) { 0 };
        enemy->shot_origins[index] = (VEC2) { 0 };
        enemy->shot_origin_set[index] = false;
        break;
    }
    case ECL_OP_FIRE:
        M_Fire(enemy, M_Index(enemy, instr));
        break;
    case ECL_OP_SET_SHOT_TYPE: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        shooter->type = (int16_t)M_Integer(enemy, instr, 1);
        shooter->color = (int16_t)M_Integer(enemy, instr, 2);
        break;
    }
    case ECL_OP_SET_SHOT_OFFSET: {
        VEC2 *const offset = &enemy->shot_offsets[M_Index(enemy, instr)];
        offset->x = M_Real(enemy, instr, 1);
        offset->y = M_Real(enemy, instr, 2);
        break;
    }
    case ECL_OP_SET_SHOT_OFFSET_POLAR: {
        VEC2 *const offset = &enemy->shot_offsets[M_Index(enemy, instr)];
        const float angle = M_Real(enemy, instr, 1);
        const float radius = M_Real(enemy, instr, 2);
        X87_SinCosScale(angle, radius, &offset->x, &offset->y);
        break;
    }
    case ECL_OP_SET_SHOT_SPAWN_DISTANCE: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        shooter->spawn_distance = M_Real(enemy, instr, 1);
        break;
    }
    case ECL_OP_SET_SHOT_ORIGIN: {
        const int32_t index = M_Index(enemy, instr);
        VEC2 *const origin = &enemy->shot_origins[index];
        origin->x = M_Real(enemy, instr, 1);
        origin->y = M_Real(enemy, instr, 2);
        enemy->shot_origin_set[index] = !(origin->x < M_NO_ORIGIN_X);
        break;
    }
    case ECL_OP_SET_SHOT_ANGLE: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        shooter->angle1 = M_Real(enemy, instr, 1);
        shooter->angle2 = M_Real(enemy, instr, 2);
        break;
    }
    case ECL_OP_SET_SHOT_SPEED:
        M_SetSpeeds(enemy, instr, M_Index(enemy, instr), 1);
        break;
    case ECL_OP_SET_SHOT_COUNT:
        M_SetCounts(enemy, instr, M_Index(enemy, instr), 1);
        break;
    case ECL_OP_SET_SHOT_SPEED_BY_DIFFICULTY: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        shooter->speed1 =
            M_Real(enemy, instr, M_BY_DIFFICULTY_FIRST + M_Difficulty());
        shooter->speed2 =
            M_Real(enemy, instr, M_BY_DIFFICULTY_SECOND + M_Difficulty());
        break;
    }
    case ECL_OP_SET_SHOT_COUNT_BY_DIFFICULTY: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        const int32_t columns =
            M_Integer(enemy, instr, M_BY_DIFFICULTY_FIRST + M_Difficulty());
        const int32_t rows =
            M_Integer(enemy, instr, M_BY_DIFFICULTY_SECOND + M_Difficulty());
        shooter->columns = (int16_t)columns;
        shooter->rows = (int16_t)rows;
        break;
    }
    case ECL_OP_SET_SHOT_SPEED_BY_RANK_3:
        M_SetSpeeds(enemy, instr, M_Index(enemy, instr), M_RankPair3());
        break;
    case ECL_OP_SET_SHOT_SPEED_BY_RANK_5:
        M_SetSpeeds(enemy, instr, M_Index(enemy, instr), M_RankPair5());
        break;
    case ECL_OP_LERP_SHOT_SPEED_BY_RANK: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        const float lower1 = M_Real(enemy, instr, 1);
        const float lower2 = M_Real(enemy, instr, 2);
        const float upper1 = M_Real(enemy, instr, 3);
        const float upper2 = M_Real(enemy, instr, 4);
        shooter->speed1 = M_LerpReal(lower1, upper1);
        shooter->speed2 = M_LerpReal(lower2, upper2);
        break;
    }
    case ECL_OP_SET_SHOT_COUNT_BY_RANK_3:
        M_SetCounts(enemy, instr, M_Index(enemy, instr), M_RankPair3());
        break;
    case ECL_OP_SET_SHOT_COUNT_BY_RANK_5:
        M_SetCounts(enemy, instr, M_Index(enemy, instr), M_RankPair5());
        break;
    case ECL_OP_LERP_SHOT_COUNT_BY_RANK: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        const int32_t lower1 = M_Integer(enemy, instr, 1);
        const int32_t lower2 = M_Integer(enemy, instr, 2);
        const int32_t upper1 = M_Integer(enemy, instr, 3);
        const int32_t upper2 = M_Integer(enemy, instr, 4);
        shooter->columns = (int16_t)M_LerpInteger(lower1, upper1);
        shooter->rows = (int16_t)M_LerpInteger(lower2, upper2);
        break;
    }
    case ECL_OP_SET_SHOT_AIM: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        shooter->aim = (BULLET_AIM)(int16_t)M_Integer(enemy, instr, 1);
        break;
    }
    case ECL_OP_SET_SHOT_SOUND: {
        BULLET_SHOOTER *const shooter = &enemy->shooters[M_Index(enemy, instr)];
        shooter->sound = M_Integer(enemy, instr, 1);
        shooter->bullet_sound = M_Integer(enemy, instr, 2);
        break;
    }
    case ECL_OP_SET_SHOT_COMMAND:
        M_SetCommand(enemy, instr);
        break;
    case ECL_OP_COPY_SHOOTER: {
        const int32_t index = M_Index(enemy, instr);
        const int32_t source = M_Integer(enemy, instr, 1);
        ASSERT(source >= 0 && source < ENEMY_SHOOTER_COUNT);
        enemy->shooters[index] = enemy->shooters[source];
        break;
    }
    case ECL_OP_CLEAR_RADIUS_TO_ITEMS:
    case ECL_OP_CLEAR_RADIUS:
    case ECL_OP_CLEAR_RADIUS_TO_ITEMS_BUT_COUNTDOWN:
    case ECL_OP_CLEAR_RADIUS_BUT_COUNTDOWN:
        M_ClearRadius(enemy, instr);
        break;
    default:
        LOG_FATAL("0x%04x is not a shot opcode", (uint16_t)instr->opcode);
    }
    return ECL_STEP_NEXT;
}
