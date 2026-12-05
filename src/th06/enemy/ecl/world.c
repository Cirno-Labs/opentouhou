#include "th06/anm.h"
#include "th06/effect.h"
#include "th06/enemy/ecl/vars.h"
#include "th06/enemy/enemy.h"
#include "th06/item.h"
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

ECL_STEP Ecl_Spawn(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    VEC3 pos = Ecl_GetArgVec3(instr, 1);
    pos.x = Ecl_GetFloatOperand(enemy, &pos.x);
    pos.y = Ecl_GetFloatOperand(enemy, &pos.y);
    pos.z = Ecl_GetFloatOperand(enemy, &pos.z);
    Enemy_Spawn(
        instr->args[0], pos, Ecl_GetArgShort(instr, 8),
        Ecl_GetArgShort(instr, 9), instr->args[5]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_AddOrbit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(
        instr->args[0] >= 0
        && instr->args[0] < (int32_t)ARRAY_SIZE(m_OrbitColors));
    ASSERT(enemy->orbits.count >= 0 && enemy->orbits.count < ENEMY_ORBIT_COUNT);
    EFFECT *const effect = Effect_Spawn(
        EFFECT_ORBIT, enemy->move.pos, 1, m_OrbitColors[instr->args[0]]);
    enemy->orbits.effects[enemy->orbits.count] = effect;
    effect->axis = Ecl_GetArgVec3(instr, 1);
    enemy->orbits.radius = Ecl_GetArgFloat(instr, 4);
    enemy->orbits.count++;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DropItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t count = instr->args[0];
    for (int32_t i = 0; i < count; i++) {
        VEC3 pos = enemy->move.pos;
        pos.x += Random_F32InRange(144.0f) - 72.0f;
        pos.y += Random_F32InRange(144.0f) - 72.0f;
        if (g_Session->player.power < 0x80) {
            Item_Spawn(pos, i == 0 ? ITEM_BIG_POWER : ITEM_POWER, ITEM_FALLING);
        } else {
            Item_Spawn(pos, ITEM_POINT, ITEM_FALLING);
        }
    }
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_StartScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Anm_StartScript(&enemy->vm, instr->args[0] + ECL_FIRST_SCRIPT);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_StartSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(instr->args[0] >= 0 && instr->args[0] < ENEMY_SPRITE_COUNT);
    Anm_StartScript(
        &enemy->vms[instr->args[0]], instr->args[1] + ECL_FIRST_SCRIPT);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTurns(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->turns.still = Ecl_GetArgShort(instr, 0);
    enemy->turns.still_from_left = Ecl_GetArgShort(instr, 1);
    enemy->turns.still_from_right = Ecl_GetArgShort(instr, 2);
    enemy->turns.left = Ecl_GetArgShort(instr, 3);
    enemy->turns.right = Ecl_GetArgShort(instr, 4);
    enemy->flags.facing = ENEMY_FACING_UNSET;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_PlaySound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Sound_Queue(instr->args[0]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SpawnEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Effect_Spawn(
        (EFFECT_TYPE)instr->args[0], enemy->move.pos, instr->args[1],
        (uint32_t)instr->args[2]);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DropItem(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Item_Spawn(enemy->move.pos, (ITEM_TYPE)instr->args[0], ITEM_FALLING);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ResumeStage(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Stage_Resume();
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_KillAll(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Enemy_KillAll();
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_InterruptScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->vm.pending_interrupt = Ecl_GetArgShort(instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_InterruptSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(instr->args[0] >= 0 && instr->args[0] < ENEMY_SPRITE_COUNT);
    enemy->vms[instr->args[0]].pending_interrupt = Ecl_GetArgShort(instr, 2);
    return ECL_STEP_NEXT;
}
