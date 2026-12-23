#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"
#include "th10/render.h"
#include "th10/stage.h"

#include "core/math/mat4.h"
#include "stg/sse.h"

#include <string.h>

#define M_SCREEN_X 224.0f
#define M_SCREEN_Y 16.0f

// Returns where the position x, y from a 3D enemy at pos starts an enemy
// of the play area: its point in the stage's space projected through the
// play area camera.
static VEC3 M_Project(const VEC3 pos, const float x, const float y)
{
    const VEC3 world = { pos.x + x, pos.y + y, pos.z };
    Render_Select(RENDER_STAGE_PLAY_AREA);
    const GFX_VIEW *const view = Render_GetWorldView();
    const MAT4 identity = Mat4_Identity();
    VEC3 out = Sse_Vec3Project(
        world, &view->viewport, &view->projection, &view->view, &identity);
    out.x -= M_SCREEN_X;
    out.z = 0.0f;
    out.y -= M_SCREEN_Y;
    return out;
}

// Spawns the enemy that runs the subroutine instr names, with the
// spawner's I and F variables. Its position after the name, operands 1
// and 2, adds to the spawner's unless the opcode is an _ABS one; a plain
// SPAWN from a 3D enemy projects it (M_Project). A _3D opcode spawns a 3D
// enemy at operands 1 to 3, the first two moved by the stage camera's
// position. Life, score and item follow the position.
ECL_STEP EnemyEcl_Spawn(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    bool absolute = false;
    bool mirrored = false;
    bool unscrolled = false;
    switch (instr->opcode) {
    case ECL_OP_SPAWN_ABS_NO_BOSS:
    case ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS:
    case ECL_OP_SPAWN_NO_BOSS:
    case ECL_OP_SPAWN_MIRRORED_NO_BOSS:
    case ECL_OP_SPAWN_3D_NO_BOSS:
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
    case ECL_OP_SPAWN_3D:
    case ECL_OP_SPAWN_3D_NO_BOSS:
        unscrolled = true;
        break;
    default:
        break;
    }
    const int32_t word = instr->args[0].i / 4 + 1;
    const ECL_ARG *const args = &instr->args[word];
    ENEMY_SPAWN spawn = { .mirrored = mirrored, .unscrolled = unscrolled };
    const float x = EnemyEcl_GetFloatOperand(enemy, instr, args[0].f, 1);
    const float y = EnemyEcl_GetFloatOperand(enemy, instr, args[1].f, 2);
    const bool plain =
        instr->opcode == ECL_OP_SPAWN || instr->opcode == ECL_OP_SPAWN_NO_BOSS;
    if (unscrolled) {
        const VEC3 camera = g_Stage->camera.position;
        spawn.pos.x = x + camera.x;
        spawn.pos.y = y + camera.y;
        spawn.pos.z = EnemyEcl_GetFloatOperand(enemy, instr, args[2].f, 3);
    } else if (absolute) {
        spawn.pos.x = x;
        spawn.pos.y = y;
    } else if (plain && (enemy->flags & ENEMY_FLAG_UNSCROLLED)) {
        spawn.pos = M_Project(enemy->final.pos, x, y);
    } else {
        spawn.pos.x = enemy->final.pos.x + x;
        spawn.pos.y = enemy->final.pos.y + y;
    }
    const int32_t life = unscrolled ? 3 : 2; // the argument of the life
    spawn.life = EnemyEcl_GetIntOperand(enemy, instr, args[life].i, life + 1);
    spawn.score =
        EnemyEcl_GetIntOperand(enemy, instr, args[life + 1].i, life + 2);
    spawn.item =
        EnemyEcl_GetIntOperand(enemy, instr, args[life + 2].i, life + 3);
    memcpy(spawn.int_vars, enemy->int_vars, sizeof(spawn.int_vars));
    memcpy(spawn.float_vars, enemy->float_vars, sizeof(spawn.float_vars));
    EnemyPool_Spawn(&spawn, instr->target);
    return ECL_STEP_NEXT;
}
