#include "th10/anm.h"

#include "th10/enemy/ecl/vars.h"
#include "th10/enemy/ecl/vm.h"
#include "th10/enemy/pool.h"

#include "core/base/assert.h"

#define M_SPRITE_LAYER 5
#define M_EFFECT_LAYER 6
// Moves a position in the play area to screen pixels.
#define M_SCREEN_X 224.0f
#define M_SCREEN_Y 16.0f
#define M_ALT_SCRIPT 5 // after the first turning script

// Starts script of the enemy's file as its sprite slot; sprite 0 sets
// the size that leaving the play area goes by, with its axes swapped.
static void M_StartSprite(
    ENEMY *const enemy, const int32_t slot, const int32_t script)
{
    ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
    const int32_t file = EnemyEcl_GetAnmSlot(enemy->anm_file);
    ASSERT(file >= 0);
    enemy->sprites[slot] =
        Anm_Spawn(ANM_SPAWN_PRIMARY_FRONT, file, script, M_SPRITE_LAYER);
    const ANM_VM *const vm = Anm_Find(enemy->sprites[slot]);
    if (slot == 0 && vm != nullptr) {
        enemy->visible_size.x = vm->sprite_height * vm->scale_y;
        enemy->visible_size.y = vm->sprite_width * vm->scale_x;
    }
    if (enemy->flags & ENEMY_FLAG_INTANGIBLE) {
        Enemy_ShowSprite(enemy, slot, false);
    }
}

ECL_STEP EnemyEcl_SelectAnm(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    enemy->anm_file = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

// Starts sprite operand 0 on script 1, or only removes it for a negative
// script. Reads operand 1 again for each use.
ECL_STEP EnemyEcl_SetSprite(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t slot = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 1);
    ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
    Anm_Remove(&enemy->sprites[slot]);
    if (script < 0) {
        return ECL_STEP_NEXT;
    }
    M_StartSprite(enemy, slot, EnemyEcl_GetIntArg(enemy, instr, 1));
    if (slot == 0) {
        enemy->main_script = EnemyEcl_GetIntArg(enemy, instr, 1);
        enemy->main_file = enemy->anm_file;
    }
    return ECL_STEP_NEXT;
}

// Starts sprite operand 0 on script 1, which for sprite 0 is also the
// first of the turning scripts.
ECL_STEP EnemyEcl_SetMainSprite(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t slot = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 1);
    ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
    Anm_Remove(&enemy->sprites[slot]);
    M_StartSprite(enemy, slot, script);
    if (slot == 0) {
        enemy->flags |= ENEMY_FLAG_FACES;
        enemy->facing_script = script;
        enemy->main_script = script;
        enemy->facing = 0;
        enemy->main_file = enemy->anm_file;
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetSpriteAlt(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t slot = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
    Anm_Remove(&enemy->sprites[slot]);
    M_StartSprite(enemy, slot, enemy->facing_script + M_ALT_SCRIPT);
    return ECL_STEP_NEXT;
}

// Starts script operand 1 of file operand 0 as an effect apart from the
// enemy, in front of the other VMs or, with opcode EFFECT_BACK_AT, behind
// them. Except with opcode EFFECT, it starts offset to the enemy's
// position, and with EFFECT_ROTATED turned by operand 2.
ECL_STEP EnemyEcl_Effect(
    ENEMY *const enemy, ECL_VM *const vm, ECL_INSTR *const instr)
{
    const int32_t file =
        EnemyEcl_GetAnmSlot(EnemyEcl_GetIntArg(enemy, instr, 0));
    ASSERT(file >= 0);
    const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 1);
    const ANM_SPAWN list = instr->opcode == ECL_OP_EFFECT_BACK_AT
        ? ANM_SPAWN_PRIMARY_BACK
        : ANM_SPAWN_PRIMARY_FRONT;
    const ANM_ID id = Anm_Spawn(list, file, script, M_EFFECT_LAYER);
    ANM_VM *const effect = Anm_Find(id);
    if (instr->opcode == ECL_OP_EFFECT || effect == nullptr) {
        return ECL_STEP_NEXT;
    }
    effect->offset = enemy->final.pos;
    if (!(enemy->flags & ENEMY_FLAG_UNSCROLLED)) {
        effect->offset.x += M_SCREEN_X;
        effect->offset.y += M_SCREEN_Y;
    }
    if (instr->opcode == ECL_OP_EFFECT_ROTATED) {
        effect->rotation.z = EnemyEcl_GetFloatArg(enemy, instr, 2);
        effect->rotation_changed = true;
    }
    return ECL_STEP_NEXT;
}
