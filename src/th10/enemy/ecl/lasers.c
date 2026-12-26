#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/laser_pool.h"

#include <string.h>

static VEC3 M_ShotPos(const ENEMY *const enemy)
{
    VEC3 pos = enemy->final.pos;
    pos.x += enemy->shot_offsets[0].x;
    pos.y += enemy->shot_offsets[0].y;
    return pos;
}

ECL_STEP EnemyEcl_LaserLine(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const ECL_OP op = instr->opcode;
    LASER_SPAWN spawn = {
        .kind = LASER_LINE,
        .pos = M_ShotPos(enemy),
        .type = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0),
        .color = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1),
        .angle = EnemyEcl_GetFloatArg(enemy, instr, 2),
        .speed = EnemyEcl_GetFloatArg(enemy, instr, 3),
        .length = EnemyEcl_GetFloatArg(enemy, instr, 4),
        .max_length = EnemyEcl_GetFloatArg(enemy, instr, 5),
        .distance = EnemyEcl_GetFloatArg(enemy, instr, 6),
        .width = EnemyEcl_GetFloatArg(enemy, instr, 7),
        .additive = op == ECL_OP_LASER_LINE || op == ECL_OP_LASER_LINE_EX,
    };
    if (op == ECL_OP_LASER_LINE_EX || op == ECL_OP_LASER_LINE_EX_UNFLAGGED) {
        const BULLET_SHOOTER *const shooter = &enemy->shooters[0];
        memcpy(spawn.commands, shooter->commands, sizeof(spawn.commands));
    }
    LaserPool_Spawn(&spawn);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_LaserBeam(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const LASER_SPAWN spawn = {
        .kind = LASER_BEAM,
        .pos = M_ShotPos(enemy),
        .type = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1),
        .color = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 2),
        .angle = EnemyEcl_GetFloatArg(enemy, instr, 3),
        .length = EnemyEcl_GetFloatArg(enemy, instr, 4),
        .max_length = EnemyEcl_GetFloatArg(enemy, instr, 5),
        .wait_frames = EnemyEcl_GetIntArg(enemy, instr, 6),
        .grow_frames = EnemyEcl_GetIntArg(enemy, instr, 7),
        .hold_frames = EnemyEcl_GetIntArg(enemy, instr, 8),
        .shrink_frames = EnemyEcl_GetIntArg(enemy, instr, 9),
        .width = EnemyEcl_GetFloatArg(enemy, instr, 10),
        .additive = instr->opcode == ECL_OP_LASER_BEAM
            || instr->opcode == ECL_OP_LASER_BEAM_EX,
    };
    const int32_t id = LaserPool_Spawn(&spawn);
    if (instr->param_mask & 1) {
        *EnemyEcl_GetIntVar(enemy, instr, 0) = id;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLaserVector(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    LASER *const laser = LaserPool_Find(EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser == nullptr) {
        return ECL_STEP_NEXT;
    }
    VEC3 *const out =
        instr->opcode == ECL_OP_SET_LASER_POS ? &laser->pos : &laser->velocity;
    out->x = EnemyEcl_GetFloatArg(enemy, instr, 1);
    out->y = EnemyEcl_GetFloatArg(enemy, instr, 2);
    out->z = 0.0f;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLaserValue(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    LASER *const laser = LaserPool_Find(EnemyEcl_GetIntArg(enemy, instr, 0));
    if (laser == nullptr) {
        return ECL_STEP_NEXT;
    }
    const float value = EnemyEcl_GetFloatArg(enemy, instr, 1);
    switch (instr->opcode) {
    case ECL_OP_SET_LASER_48:
        laser->speed = value;
        break;
    case ECL_OP_SET_LASER_44:
        laser->width = value;
        break;
    case ECL_OP_SET_LASER_3C:
        laser->angle = value;
        break;
    default:
        laser->turn_speed = value;
        break;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_FreeLasers(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    LaserPool_FreeAll();
    return ECL_STEP_NEXT;
}
