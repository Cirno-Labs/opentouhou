#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"

// The life of the enemies that opcodes 83 and 84 spawn.
#define M_SPAWN_LIFE 10

ECL_STEP EnemyEcl_Spawn(ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (enemy->life > 0) {
        const int32_t sub = instr->args[0].i;
        EnemyPool_SpawnWithVars(
            sub, enemy->pos, M_SPAWN_LIFE, &enemy->script.state->vars);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SpawnRelative(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    if (enemy->life <= 0) {
        return ECL_STEP_NEXT;
    }
    // Word 0 is the subroutine even when its mask bit is set.
    const VEC3 offset = {
        EnemyEcl_GetFloatArg(enemy, instr, 1),
        EnemyEcl_GetFloatArg(enemy, instr, 2),
        EnemyEcl_GetFloatArg(enemy, instr, 3),
    };
    const VEC3 pos = Vec3_Add(offset, enemy->pos);
    EnemyPool_SpawnWithVars(
        instr->args[0].i, pos, M_SPAWN_LIFE, &enemy->script.state->vars);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearEnemies(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    EnemyPool_ClearNonTargets();
    return ECL_STEP_NEXT;
}
