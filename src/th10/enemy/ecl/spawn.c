#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"

#include "core/base/log.h"

#include <string.h>

// Spawns the enemy that runs the subroutine instr names: at the position
// after the name, operands 1 and 2, from the spawner's unless the opcode
// is an _ABS one, with life, score and item, operands 3 to 5, and the
// spawner's I and F variables.
ECL_STEP EnemyEcl_Spawn(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    bool absolute = false;
    bool mirrored = false;
    switch (instr->opcode) {
    case ECL_OP_SPAWN_ABS_NO_BOSS:
    case ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS:
    case ECL_OP_SPAWN_NO_BOSS:
    case ECL_OP_SPAWN_MIRRORED_NO_BOSS:
        if (g_EnemyPool->bosses[0] != nullptr) {
            return ECL_STEP_NEXT;
        }
        break;
    default:
        break;
    }
    switch (instr->opcode) {
    case ECL_OP_SPAWN_ABS:
    case ECL_OP_SPAWN_ABS_NO_BOSS:
        absolute = true;
        break;
    case ECL_OP_SPAWN_MIRRORED:
    case ECL_OP_SPAWN_MIRRORED_NO_BOSS:
        mirrored = true;
        break;
    case ECL_OP_SPAWN_ABS_MIRRORED:
    case ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS:
        absolute = true;
        mirrored = true;
        break;
    default:
        break;
    }
    if (!absolute && (enemy->flags & ENEMY_FLAG_UNSCROLLED)) {
        LOG_FATAL("ECL spawns from a 3D enemy are not run yet");
    }
    const int32_t word = instr->args[0].i / 4 + 1;
    const ECL_ARG *const args = &instr->args[word];
    ENEMY_SPAWN spawn = { .mirrored = mirrored };
    const float x = EnemyEcl_GetFloatOperand(enemy, instr, args[0].f, 1);
    const float y = EnemyEcl_GetFloatOperand(enemy, instr, args[1].f, 2);
    if (absolute) {
        spawn.pos.x = x;
        spawn.pos.y = y;
    } else {
        spawn.pos.x = enemy->final.pos.x + x;
        spawn.pos.y = enemy->final.pos.y + y;
    }
    spawn.life = EnemyEcl_GetIntOperand(enemy, instr, args[2].i, 3);
    spawn.score = EnemyEcl_GetIntOperand(enemy, instr, args[3].i, 4);
    spawn.item = EnemyEcl_GetIntOperand(enemy, instr, args[4].i, 5);
    memcpy(spawn.int_vars, enemy->int_vars, sizeof(spawn.int_vars));
    memcpy(spawn.float_vars, enemy->float_vars, sizeof(spawn.float_vars));
    EnemyPool_Spawn(&spawn, instr->target);
    return ECL_STEP_NEXT;
}
