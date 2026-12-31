#include "th11/d3dx.h"
#include "th11/enemy/ecl/host.h"
#include "th11/enemy/ecl/vm.h"
#include "th11/enemy/pool.h"
#include "th11/playfield.h"
#include "th11/render.h"

#include "core/base/assert.h"
#include "core/math/mat4.h"

#include <string.h>

static VEC3 M_Project(const VEC3 pos, const float x, const float y)
{
    const VEC3 world = { pos.x + x, pos.y + y, pos.z };
    Render_SelectPerspective(RENDER_STAGE_PLAY_AREA);
    const GFX_VIEW *const view = Render_GetWorldView();
    const MAT4 identity = Mat4_Identity();
    VEC3 out = D3dx_Vec3Project(world, view, &identity);
    out = Playfield_FromScreen(out);
    out.z = 0.0f;
    return out;
}

ECL_STEP EnemyEcl_ExecuteSpawn(ENEMY *const enemy, const ECL_INSTR *const instr)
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
    const int32_t word = (int32_t)((uint32_t)instr->args[0].i + 4u) / 4;
    ASSERT(word >= 0 && word + (unscrolled ? 6 : 5) <= instr->word_count);
    const ECL_ARG *const args = &instr->args[word];
    ENEMY_SPAWN spawn = { .mirrored = mirrored, .unscrolled = unscrolled };
    const float x =
        EnemyEcl_GetFloatOperand(&enemy->script, instr, args[0].f, 1);
    const float y =
        EnemyEcl_GetFloatOperand(&enemy->script, instr, args[1].f, 2);
    const bool plain =
        instr->opcode == ECL_OP_SPAWN || instr->opcode == ECL_OP_SPAWN_NO_BOSS;
    if (unscrolled) {
        const VEC3 camera = Render_GetCamera(RENDER_STAGE_PLAY_AREA)->position;
        spawn.pos.x = x + camera.x;
        spawn.pos.y = y + camera.y;
        spawn.pos.z =
            EnemyEcl_GetFloatOperand(&enemy->script, instr, args[2].f, 3);
    } else if (absolute) {
        spawn.pos.x = x;
        spawn.pos.y = y;
    } else if (plain && (enemy->flags & ENEMY_FLAG_UNSCROLLED)) {
        spawn.pos = M_Project(enemy->final.pos, x, y);
    } else if (mirrored) {
        spawn.pos.x = x + enemy->final.pos.x;
        spawn.pos.y = y + enemy->final.pos.y;
    } else {
        spawn.pos.x = enemy->final.pos.x + x;
        spawn.pos.y = enemy->final.pos.y + y;
    }
    const int32_t life = unscrolled ? 3 : 2;
    spawn.life =
        EnemyEcl_GetIntOperand(&enemy->script, instr, args[life].i, life + 1);
    spawn.score = EnemyEcl_GetIntOperand(
        &enemy->script, instr, args[life + 1].i, life + 2);
    spawn.item = EnemyEcl_GetIntOperand(
        &enemy->script, instr, args[life + 2].i, life + 3);
    memcpy(spawn.int_vars, enemy->int_vars, sizeof(spawn.int_vars));
    memcpy(spawn.float_vars, enemy->float_vars, sizeof(spawn.float_vars));
    EnemyPool_Spawn(&spawn, instr->target);
    return ECL_STEP_NEXT;
}
