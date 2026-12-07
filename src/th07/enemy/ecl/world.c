#include "th07/anm.h"
#include "th07/effect_pool.h"
#include "th07/enemy/ecl/vars.h"
#include "th07/enemy/pool.h"
#include "th07/item_pool.h"
#include "th07/player.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/random.h"

#define M_ORBIT_EFFECT 0xd
#define M_POWER_FULL 0x80
#define M_DROP_SPREAD 128.0f

static const uint32_t m_OrbitColors[0x1c] = {
    COLOR_ARGB(0xff, 0xf0, 0xf0, 0xf0),
    COLOR_ARGB(0xff, 0xf0, 0xf0, 0xf0),
    COLOR_WHITE,
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xe0, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xff),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xe0, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xff, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_ARGB(0xff, 0xff, 0xe0, 0xe0),
    COLOR_WHITE,
};

static void M_ScatterItems(
    ENEMY *const enemy, const ECL_INSTR *const instr, const bool power)
{
    const int32_t count = EnemyEcl_GetIntArg(enemy, instr, 0);
    for (int32_t i = 0; i < count; i++) {
        VEC3 pos = enemy->move.pos;
        pos.x += Random_F32InRange(M_DROP_SPREAD) - 64.0f;
        pos.y += Random_F32InRange(M_DROP_SPREAD) - 64.0f;
        if (power && X87_Ftol(g_Session->player.power) < M_POWER_FULL) {
            ItemPool_Spawn(
                pos, i == 0 ? ITEM_BIG_POWER : ITEM_POWER, ITEM_FALLING);
        } else {
            ItemPool_Spawn(pos, ITEM_POINT, ITEM_FALLING);
        }
    }
}

ECL_STEP EnemyEcl_AddOrbit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t color = instr->args[0].i;
    ASSERT(color >= 0 && color < (int32_t)ARRAY_SIZE(m_OrbitColors));
    ASSERT(enemy->orbits.count >= 0 && enemy->orbits.count < ENEMY_ORBIT_COUNT);
    EFFECT *const effect = EffectPool_Spawn(
        (EFFECT_TYPE)M_ORBIT_EFFECT, enemy->move.pos, 1, m_OrbitColors[color]);
    enemy->orbits.effects[enemy->orbits.count] = effect;
    effect->axis =
        (VEC3) { instr->args[1].f, instr->args[2].f, instr->args[3].f };
    enemy->orbits.radius = instr->args[4].f;
    enemy->orbits.count++;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Spawn(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const bool relative = instr->opcode == ECL_OP_SPAWN_RELATIVE;
    if (enemy->life <= 0) {
        return ECL_STEP_NEXT;
    }
    VEC3 pos = {
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[1].f, 2),
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[2].f, 4),
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[3].f, 8),
    };
    if (relative) {
        pos = Vec3_Add(pos, enemy->move.pos);
    }
    // The arguments evaluate in the order of the decompilation.
    const int32_t life = EnemyEcl_GetIntArg(enemy, instr, 4);
    const int32_t item = EnemyEcl_GetIntArg(enemy, instr, 5);
    const int32_t score = EnemyEcl_GetIntArg(enemy, instr, 6);
    EnemyPool_SpawnWithVars(
        instr->args[0].i, pos, life, item, score, &enemy->script.state.vars);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StartScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Anm_StartScript(
        &enemy->vm, EnemyEcl_GetIntArg(enemy, instr, 0) + ECL_FIRST_SCRIPT);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StartSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The original writes past its two sprites for a larger index.
    ASSERT(EnemyEcl_GetIntArg(enemy, instr, 0) < ENEMY_SPRITE_COUNT);
    const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 1);
    if (script >= 0) {
        const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
        ASSERT(index >= 0);
        Anm_StartScript(
            &enemy->vms[index],
            EnemyEcl_GetIntArg(enemy, instr, 1) + ECL_FIRST_SCRIPT);
    } else {
        const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
        ASSERT(index >= 0);
        enemy->vms[index].script_index = -1;
    }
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

ECL_STEP EnemyEcl_InterruptScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->vm.pending_interrupt = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = instr->args[0].i;
    ASSERT(index >= 0 && index < ENEMY_SPRITE_COUNT);
    enemy->vms[index].pending_interrupt = (int16_t)instr->args[1].i;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetSpriteRotation(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->vm.rotation.z = EnemyEcl_GetFloatArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTrail(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The original also fills the strip vertices for ENEMY_TRAIL_STRIP,
    // which the draw fills again before it reads them.
    enemy->trail.flags = (uint8_t)instr->args[0].i;
    enemy->trail.count = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    enemy->trail.contact_count = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 2);
    enemy->trail.step = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 3);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SpawnEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The arguments evaluate in the order of the decompilation.
    const int32_t type = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t count = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t color = *EnemyEcl_GetIntVar(enemy, instr, 2);
    EffectPool_Spawn(
        (EFFECT_TYPE)type, enemy->move.pos, count, (uint32_t)color);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SpawnMovingEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const VEC3 velocity = {
        EnemyEcl_GetFloatArg(enemy, instr, 3),
        EnemyEcl_GetFloatArg(enemy, instr, 4),
        EnemyEcl_GetFloatArg(enemy, instr, 5),
    };
    const int32_t type = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t count = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t color = *EnemyEcl_GetIntVar(enemy, instr, 2);
    EffectPool_SpawnMoving(
        (EFFECT_TYPE)type, enemy->move.pos, velocity, count, (uint32_t)color);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetEffectColor(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float red = EnemyEcl_GetFloatArg(enemy, instr, 0);
    const float green = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float blue = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float alpha = EnemyEcl_GetFloatArg(enemy, instr, 3);
    EffectPool_SetColorScale(red, green, blue, alpha);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DropItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_ScatterItems(enemy, instr, true);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DropPointItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_ScatterItems(enemy, instr, false);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DropItem(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ItemPool_Spawn(
        enemy->move.pos, (ITEM_TYPE)EnemyEcl_GetIntArg(enemy, instr, 0),
        ITEM_FALLING);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearEnemies(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyPool_ClearForBonus(ECL_CLEAR_BONUS, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PlaySound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Sound_PlayEffect(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetStageLabel(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Stage_JumpToLabel(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AddCherry(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Player_AddCherry(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}
