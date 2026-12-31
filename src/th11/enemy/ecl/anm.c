#include "th11/enemy/ecl/host.h"
#include "th11/playfield.h"

#include "core/base/assert.h"

static int32_t M_Integer(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetIntArg(&enemy->script, instr, n);
}

static void M_Start(
    ENEMY *const enemy, const int32_t slot, const int32_t script,
    const int32_t layer, const bool metrics)
{
    ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
    Anm_Remove(&enemy->sprites[slot]);
    const int32_t file = EnemyEcl_GetAnmSlot(enemy->anm_file);
    ASSERT(file >= 0);
    enemy->sprites[slot] =
        Anm_Spawn(ANM_SPAWN_PRIMARY_FRONT, file, script, layer);
    const ANM_VM *const vm = Anm_Find(enemy->sprites[slot]);
    ASSERT(vm != nullptr);
    if (slot == 0 && metrics) {
        enemy->visible_size.x = vm->sprite_height * vm->scale_y;
        enemy->visible_size.y = vm->sprite_width * vm->scale_x;
    }
    if ((enemy->flags & ENEMY_FLAG_INTANGIBLE) != 0 && metrics) {
        Enemy_ShowSprite(enemy, slot, false);
    }
}

ECL_STEP EnemyEcl_ExecuteAnm(ENEMY *const enemy, const ECL_INSTR *const instr)
{
    switch (instr->opcode) {
    case ECL_OP_SELECT_ANM:
        enemy->anm_file = M_Integer(enemy, instr, 0);
        break;
    case ECL_OP_SET_SPRITE: {
        const int32_t slot = M_Integer(enemy, instr, 0);
        const int32_t script = M_Integer(enemy, instr, 1);
        ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
        Anm_Remove(&enemy->sprites[slot]);
        if (script >= 0) {
            M_Start(
                enemy, slot, M_Integer(enemy, instr, 1),
                (int32_t)((uint32_t)enemy->layer_base + 6u), true);
            if (slot == 0) {
                enemy->main_script = M_Integer(enemy, instr, 1);
                enemy->main_file = enemy->anm_file;
            }
        }
        break;
    }
    case ECL_OP_SET_MAIN_SPRITE: {
        const int32_t slot = M_Integer(enemy, instr, 0);
        const int32_t script = M_Integer(enemy, instr, 1);
        M_Start(enemy, slot, script, 7, true);
        if (slot == 0) {
            enemy->flags |= ENEMY_FLAG_FACES;
            enemy->facing_script = script;
            enemy->facing = 0;
            enemy->main_script = script;
            enemy->main_file = enemy->anm_file;
        }
        break;
    }
    case ECL_OP_RESET_MAIN_SPRITE:
        M_Start(enemy, 0, enemy->facing_script, 7, false);
        enemy->flags &= ~(uint32_t)ENEMY_FLAG_FACES;
        enemy->facing = 0;
        enemy->main_script = enemy->facing_script;
        enemy->main_file = enemy->anm_file;
        break;
    case ECL_OP_SET_SPRITE_ALT:
    case ECL_OP_SET_SPRITE_ALT_OFFSET: {
        const int32_t slot = M_Integer(enemy, instr, 0);
        ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
        Anm_Remove(&enemy->sprites[slot]);
        const int32_t offset = instr->opcode == ECL_OP_SET_SPRITE_ALT_OFFSET
            ? M_Integer(enemy, instr, 1)
            : 0;
        const int32_t script =
            (int32_t)((uint32_t)enemy->facing_script + (uint32_t)offset + 5u);
        M_Start(enemy, slot, script, 7, true);
        break;
    }
    case ECL_OP_INTERRUPT_SPRITE: {
        const int32_t slot = M_Integer(enemy, instr, 0);
        const int16_t event = (int16_t)M_Integer(enemy, instr, 1);
        ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
        Anm_Interrupt(enemy->sprites[slot], event);
        break;
    }
    case ECL_OP_SET_SPRITE_ANGLE: {
        const int32_t slot = M_Integer(enemy, instr, 0);
        ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
        ANM_VM *const vm = Anm_Find(enemy->sprites[slot]);
        if (vm == nullptr) {
            enemy->sprites[slot] = 0;
            break;
        }
        vm->rotation.z = EnemyEcl_GetFloatArg(&enemy->script, instr, 1);
        vm->rotation_changed = true;
        break;
    }
    case ECL_OP_EFFECT_AT:
    case ECL_OP_EFFECT:
    case ECL_OP_EFFECT_BACK_AT:
    case ECL_OP_EFFECT_ROTATED: {
        int32_t script;
        int32_t file;
        if (instr->opcode == ECL_OP_EFFECT) {
            file = EnemyEcl_GetAnmSlot(M_Integer(enemy, instr, 0));
            script = M_Integer(enemy, instr, 1);
        } else {
            script = M_Integer(enemy, instr, 1);
            file = EnemyEcl_GetAnmSlot(M_Integer(enemy, instr, 0));
        }
        ASSERT(file >= 0);
        const bool positioned = instr->opcode != ECL_OP_EFFECT;
        const bool back = instr->opcode == ECL_OP_EFFECT_BACK_AT;
        const ANM_SPAWN list =
            back ? ANM_SPAWN_PRIMARY_BACK : ANM_SPAWN_PRIMARY_FRONT;
        const VEC3 pos = (enemy->flags & ENEMY_FLAG_UNSCROLLED) != 0
            ? enemy->final.pos
            : Playfield_ToScreen(enemy->final.pos);
        const ANM_ID id = positioned //
            ? Anm_SpawnAt(list, file, script, 8, pos)
            : Anm_Spawn(list, file, script, 8);
        if (instr->opcode == ECL_OP_EFFECT_ROTATED) {
            ANM_VM *const vm = Anm_Find(id);
            ASSERT(vm != nullptr);
            vm->pos_offset = pos;
            vm->rotation.z = EnemyEcl_GetFloatArg(&enemy->script, instr, 2);
            vm->rotation_changed = true;
        }
        break;
    }
    }
    return ECL_STEP_NEXT;
}
