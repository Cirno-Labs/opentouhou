#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/laser_pool.h"
#include "th095/player.h"

#include "stg/angle.h"

#define M_BEAM_SPEED 8.0f
#define M_MOVING_BEAM_SPEED 2.0f
#define M_FAST_BEAM_SPEED 5.0f

static VEC3 M_ShotPos(const ENEMY *const enemy)
{
    return Vec3_Add(enemy->world_pos, enemy->shot_offset);
}

// Returns word n of instr as an angle, turned toward Aya from pos when
// aimed is set.
static float M_Angle(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n,
    const bool aimed, const VEC3 pos)
{
    const float aim = aimed ? Player_AngleFrom(pos) : 0.0f;
    return Angle_AddNormalizeWide(EnemyEcl_GetFloatArg(enemy, instr, n), aim);
}

// Moves a following beam to photo target 0, while there is one.
static void M_FollowTarget(VEC3 *const pos)
{
    const ENEMY *const target = g_EnemyPool->photo_targets[0];
    if (target != nullptr) {
        *pos = target->pos;
    }
}

// Spawns a line laser at the enemy's shot position: words 0 to 5 are the
// type, the color, the speed, the angle, the length and the width. It
// starts with no length; opcode 146 turns it toward Aya.
ECL_STEP EnemyEcl_LaserLine(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const VEC3 pos = M_ShotPos(enemy);
    const bool aimed = instr->opcode == ECL_OP_LASER_AT_PLAYER;
    const LASER_SPAWN spawn = {
        .kind = LASER_LINE,
        .pos = pos,
        .type = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0),
        .color = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1),
        .speed = EnemyEcl_GetFloatArg(enemy, instr, 2),
        .angle = M_Angle(enemy, instr, 3, aimed, pos),
        .max_length = EnemyEcl_GetFloatArg(enemy, instr, 4),
        .width = EnemyEcl_GetFloatArg(enemy, instr, 5),
    };
    LaserPool_Spawn(&spawn);
    return ECL_STEP_NEXT;
}

// Spawns a beam at the enemy's shot position: words 0 to 10 are the type,
// the color, the angle, the length, the width, the frames that it waits,
// grows, holds and shrinks, its turn speed and whether it follows photo
// target 0. Opcodes 155 to 157 add its velocity in words 11 and 12; the
// growing ones start with no length; the AT_PLAYER ones turn it toward
// Aya.
ECL_STEP EnemyEcl_LaserBeam(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const ECL_OP op = instr->opcode;
    const VEC3 pos = M_ShotPos(enemy);
    const bool aimed = op == ECL_OP_ROTATING_LASER_AT_PLAYER
        || op == ECL_OP_GROWING_LASER_AT_PLAYER
        || op == ECL_OP_MOVING_LASER_AT_PLAYER;
    LASER_SPAWN spawn = {
        .kind = LASER_BEAM,
        .pos = pos,
        .speed = M_BEAM_SPEED,
        .type = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0),
        .color = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1),
        .angle = M_Angle(enemy, instr, 2, aimed, pos),
        .max_length = EnemyEcl_GetFloatArg(enemy, instr, 3),
        .width = EnemyEcl_GetFloatArg(enemy, instr, 4),
        .wait_frames = EnemyEcl_GetIntArg(enemy, instr, 5),
        .grow_frames = EnemyEcl_GetIntArg(enemy, instr, 6),
        .hold_frames = EnemyEcl_GetIntArg(enemy, instr, 7),
        .shrink_frames = EnemyEcl_GetIntArg(enemy, instr, 8),
        .turn_speed = M_Angle(enemy, instr, 9, false, pos),
        .follow = (instr->args[10].i & 1) != 0 ? M_FollowTarget : nullptr,
    };
    const bool growing =
        op == ECL_OP_GROWING_LASER || op == ECL_OP_GROWING_LASER_AT_PLAYER;
    spawn.length = growing ? 0.0f : spawn.max_length;
    if (op == ECL_OP_MOVING_LASER || op == ECL_OP_MOVING_LASER_AT_PLAYER
        || op == ECL_OP_MOVING_LASER_FAST) {
        spawn.velocity.x = EnemyEcl_GetFloatArg(enemy, instr, 11);
        spawn.velocity.y = EnemyEcl_GetFloatArg(enemy, instr, 12);
        const bool fast = op == ECL_OP_MOVING_LASER_FAST;
        spawn.speed = fast ? M_FAST_BEAM_SPEED : M_MOVING_BEAM_SPEED;
    }
    LaserPool_Spawn(&spawn);
    return ECL_STEP_NEXT;
}
