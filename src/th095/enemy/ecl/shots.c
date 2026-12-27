#include "th095/bullet_pool.h"
#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/laser_pool.h"
#include "th095/player.h"

#include "core/base/assert.h"
#include "core/base/log.h"
#include "stg/random.h"

#include <string.h>

// The bits of the mask of a shot that read its words through variables:
// the type and the color share word 0, the others take words 1 to 6.
typedef enum {
    M_SHOT_TYPE = 0x1,
    M_SHOT_COLOR = 0x2,
    M_SHOT_COLUMNS = 0x4,
    M_SHOT_ROWS = 0x8,
    M_SHOT_SPEED1 = 0x10,
    M_SHOT_SPEED2 = 0x20,
    M_SHOT_ANGLE1 = 0x40,
    M_SHOT_ANGLE2 = 0x80,
} M_SHOT_MASK;

static bool m_StubLogged[ECL_OP_COUNT];

static int32_t M_GetInt(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t value,
    const uint16_t bit)
{
    if ((instr->param_mask & bit) != 0) {
        return EnemyEcl_GetIntOperand(enemy, value);
    }
    return value;
}

static float M_GetFloat(
    ENEMY *const enemy, const ECL_INSTR *const instr, const float value,
    const uint16_t bit)
{
    if ((instr->param_mask & bit) != 0) {
        return EnemyEcl_GetFloatOperand(enemy, value);
    }
    return value;
}

// Fires the pattern of instr, an opcode 86 to 94 one, from the enemy's
// shooter: words 0 to 7 are the type and the color, the columns, the
// rows, both speeds, both angles and the flags. Does nothing while Aya is
// nearer than the minimum distance.
static void M_Fire(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    const float dx = enemy->world_pos.x - g_Player->pos.x;
    const float dy = enemy->world_pos.y - g_Player->pos.y;
    if (enemy->min_shot_distance_squared > 0.0f
        && dx * dx + dy * dy < enemy->min_shot_distance_squared) {
        return;
    }
    BULLET_SHOOTER *const shooter = &enemy->shooter;
    shooter->pos = Vec3_Add(enemy->world_pos, enemy->shot_offset);
    const int16_t type = (int16_t)(instr->args[0].i & 0xffff);
    const int16_t color = (int16_t)((uint32_t)instr->args[0].i >> 16);
    shooter->type = (int16_t)M_GetInt(enemy, instr, type, M_SHOT_TYPE);
    shooter->aim = (BULLET_AIM)(instr->opcode - ECL_OP_FIRE_FAN_AT_PLAYER);
    shooter->columns =
        (int16_t)M_GetInt(enemy, instr, instr->args[1].i, M_SHOT_COLUMNS);
    shooter->rows =
        (int16_t)M_GetInt(enemy, instr, instr->args[2].i, M_SHOT_ROWS);
    shooter->angle1 = M_GetFloat(enemy, instr, instr->args[5].f, M_SHOT_ANGLE1);
    shooter->speed1 = M_GetFloat(enemy, instr, instr->args[3].f, M_SHOT_SPEED1);
    shooter->angle2 = M_GetFloat(enemy, instr, instr->args[6].f, M_SHOT_ANGLE2);
    shooter->speed2 = M_GetFloat(enemy, instr, instr->args[4].f, M_SHOT_SPEED2);
    // Scripts may set 0x1000 among the flags, which nothing reads.
    shooter->flags = (uint32_t)instr->args[7].i;
    shooter->color = (int16_t)M_GetInt(enemy, instr, color, M_SHOT_COLOR);
    BulletPool_FirePattern(shooter);
}

void EnemyEcl_UpdateShots(ENEMY *const enemy)
{
    if (enemy->life <= 0 || enemy->shot_interval <= 0) {
        return;
    }
    FrameTimer_Tick(&enemy->shot_timer, 1.0f);
    if (enemy->shot_timer.current >= enemy->shot_interval) {
        M_Fire(enemy, &enemy->held_shot);
        FrameTimer_Set(&enemy->shot_timer, 0);
    }
}

ECL_STEP EnemyEcl_Fire(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (enemy->life <= 0) {
        return ECL_STEP_NEXT;
    }
    if (enemy->flags.hold_fire) {
        enemy->held_shot = *instr;
        return ECL_STEP_NEXT;
    }
    M_Fire(enemy, instr);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetInterval(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->shot_interval = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (enemy->shot_interval == 0) {
        return ECL_STEP_NEXT;
    }
    if (instr->opcode == ECL_OP_SET_INTERVAL_RANDOM) {
        const uint32_t start =
            Random_U32InRange((uint32_t)enemy->shot_interval);
        FrameTimer_Set(&enemy->shot_timer, (int32_t)start);
    } else {
        FrameTimer_Reset(&enemy->shot_timer);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_HoldFire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->flags.hold_fire = true;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ReleaseFire(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->flags.hold_fire = false;
    return ECL_STEP_NEXT;
}

// Fires the shooter as the last pattern left it, from pos plus the
// offset rather than world_pos.
ECL_STEP EnemyEcl_FireAgain(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->shooter.pos = Vec3_Add(enemy->pos, enemy->shot_offset);
    BulletPool_FirePattern(&enemy->shooter);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotOffset(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->shot_offset.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->shot_offset.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    enemy->shot_offset.z = 0.0f;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetShotCommand(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0 && index < BULLET_COMMAND_COUNT);
    BULLET_COMMAND *const command = &enemy->shooter.commands[index];
    command->flag = (uint32_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    command->concurrent = EnemyEcl_GetIntArg(enemy, instr, 2) != 0;
    command->frames = EnemyEcl_GetIntArg(enemy, instr, 3);
    command->count = EnemyEcl_GetIntArg(enemy, instr, 4);
    command->args[0] = EnemyEcl_GetFloatArg(enemy, instr, 5);
    command->args[1] = EnemyEcl_GetFloatArg(enemy, instr, 6);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearBullets(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    BulletPool_FadeAll();
    LaserPool_CancelAll();
    return ECL_STEP_NEXT;
}

// Sets the sound that a pattern plays as it fires, none when word 0 is
// negative, and the sound of its bullets' behaviors.
ECL_STEP EnemyEcl_SetShotSound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    BULLET_SHOOTER *const shooter = &enemy->shooter;
    const int32_t sound = EnemyEcl_GetIntArg(enemy, instr, 0);
    if (sound >= 0) {
        shooter->sound = sound;
        shooter->flags |= BULLET_FLAG_SOUND;
    } else {
        shooter->flags &= ~(uint32_t)BULLET_FLAG_SOUND;
    }
    shooter->bullet_sound = EnemyEcl_GetIntArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ShotStub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (!m_StubLogged[instr->opcode]) {
        LOG_WARNING("ECL opcode %d is not ported", instr->opcode);
        m_StubLogged[instr->opcode] = true;
    }
    return ECL_STEP_NEXT;
}
