#include "th06/anm.h"
#include "th06/effect_pool.h"
#include "th06/enemy/ecl/vars.h"
#include "th06/enemy/pool.h"
#include "th06/item_pool.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/utils.h"
#include "stg/random.h"

static const uint32_t m_OrbitColors[0x1c] = {
    COLOR_ARGB(0xff, 0xf0, 0xf0, 0xf0), COLOR_ARGB(0xff, 0xf0, 0xf0, 0xf0),
    COLOR_ARGB(0xff, 0xff, 0xff, 0xff), COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0), COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xff), COLOR_ARGB(0xff, 0xff, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xff), COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff), COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xff), COLOR_ARGB(0xff, 0xe0, 0xff, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xff), COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0), COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0), COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0), COLOR_ARGB(0xff, 0xff, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xff, 0xe0), COLOR_ARGB(0xff, 0xff, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0), COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0), COLOR_ARGB(0xff, 0xff, 0xff, 0xff),
};

ECL_STEP EnemyEcl_Spawn(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    VEC3 pos = EnemyEcl_GetArgVec3(instr, 1);
    pos.x = EnemyEcl_GetFloatOperand(enemy, &pos.x);
    pos.y = EnemyEcl_GetFloatOperand(enemy, &pos.y);
    pos.z = EnemyEcl_GetFloatOperand(enemy, &pos.z);
    EnemyPool_Spawn(
        instr->args[0], pos, EnemyEcl_GetArgShort(instr, 8),
        EnemyEcl_GetArgShort(instr, 9), instr->args[5]);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AddOrbit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(
        instr->args[0] >= 0
        && instr->args[0] < (int32_t)ARRAY_SIZE(m_OrbitColors));
    ASSERT(enemy->orbits.count >= 0 && enemy->orbits.count < ENEMY_ORBIT_COUNT);
    EFFECT *const effect = EffectPool_Spawn(
        EFFECT_ORBIT, enemy->move.pos, 1, m_OrbitColors[instr->args[0]]);
    enemy->orbits.effects[enemy->orbits.count] = effect;
    effect->axis = EnemyEcl_GetArgVec3(instr, 1);
    enemy->orbits.radius = EnemyEcl_GetArgFloat(instr, 4);
    enemy->orbits.count++;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DropItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t count = instr->args[0];
    for (int32_t i = 0; i < count; i++) {
        VEC3 pos = enemy->move.pos;
        pos.x += Random_F32InRange(144.0f) - 72.0f;
        pos.y += Random_F32InRange(144.0f) - 72.0f;
        if (g_Session->player.power < 0x80) {
            ItemPool_Spawn(
                pos, i == 0 ? ITEM_BIG_POWER : ITEM_POWER, ITEM_FALLING);
        } else {
            ItemPool_Spawn(pos, ITEM_POINT, ITEM_FALLING);
        }
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StartScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Anm_StartScript(&enemy->vm, instr->args[0] + ECL_FIRST_SCRIPT);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StartSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(instr->args[0] >= 0 && instr->args[0] < ENEMY_SPRITE_COUNT);
    Anm_StartScript(
        &enemy->vms[instr->args[0]], instr->args[1] + ECL_FIRST_SCRIPT);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTurns(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->turns.still = EnemyEcl_GetArgShort(instr, 0);
    enemy->turns.still_from_left = EnemyEcl_GetArgShort(instr, 1);
    enemy->turns.still_from_right = EnemyEcl_GetArgShort(instr, 2);
    enemy->turns.left = EnemyEcl_GetArgShort(instr, 3);
    enemy->turns.right = EnemyEcl_GetArgShort(instr, 4);
    enemy->flags.facing = ENEMY_FACING_UNSET;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PlaySound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Sound_PlayEffect(instr->args[0]);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SpawnEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EffectPool_Spawn(
        (EFFECT_TYPE)instr->args[0], enemy->move.pos, instr->args[1],
        (uint32_t)instr->args[2]);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DropItem(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ItemPool_Spawn(enemy->move.pos, (ITEM_TYPE)instr->args[0], ITEM_FALLING);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ResumeStage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Stage_Resume();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_KillAll(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyPool_KillAll();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->vm.pending_interrupt = EnemyEcl_GetArgShort(instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(instr->args[0] >= 0 && instr->args[0] < ENEMY_SPRITE_COUNT);
    enemy->vms[instr->args[0]].pending_interrupt =
        EnemyEcl_GetArgShort(instr, 2);
    return ECL_STEP_NEXT;
}
