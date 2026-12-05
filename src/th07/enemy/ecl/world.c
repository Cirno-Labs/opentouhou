#include "th07/anm.h"
#include "th07/effect.h"
#include "th07/enemy/ecl/vars.h"
#include "th07/enemy/enemy.h"
#include "th07/item.h"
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
    const int32_t count = Ecl_GetIntArg(enemy, instr, 0);
    for (int32_t i = 0; i < count; i++) {
        VEC3 pos = enemy->move.pos;
        pos.x += Random_F32InRange(M_DROP_SPREAD) - 64.0f;
        pos.y += Random_F32InRange(M_DROP_SPREAD) - 64.0f;
        if (power && X87_Ftol(g_Session->player.power) < M_POWER_FULL) {
            Item_Spawn(pos, i == 0 ? ITEM_BIG_POWER : ITEM_POWER, ITEM_FALLING);
        } else {
            Item_Spawn(pos, ITEM_POINT, ITEM_FALLING);
        }
    }
}

ECL_STEP Ecl_AddOrbit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t color = instr->args[0].i;
    ASSERT(color >= 0 && color < (int32_t)ARRAY_SIZE(m_OrbitColors));
    ASSERT(enemy->orbits.count >= 0 && enemy->orbits.count < ENEMY_ORBIT_COUNT);
    EFFECT *const effect = Effect_Spawn(
        (EFFECT_TYPE)M_ORBIT_EFFECT, enemy->move.pos, 1, m_OrbitColors[color]);
    enemy->orbits.effects[enemy->orbits.count] = effect;
    effect->axis =
        (VEC3) { instr->args[1].f, instr->args[2].f, instr->args[3].f };
    enemy->orbits.radius = instr->args[4].f;
    enemy->orbits.count++;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_Spawn(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const bool relative = instr->opcode == ECL_OP_SPAWN_RELATIVE;
    if (enemy->life <= 0) {
        return ECL_STEP_NEXT;
    }
    VEC3 pos = {
        Ecl_GetFloatOperand(enemy, instr, instr->args[1].f, 2),
        Ecl_GetFloatOperand(enemy, instr, instr->args[2].f, 4),
        Ecl_GetFloatOperand(enemy, instr, instr->args[3].f, 8),
    };
    if (relative) {
        pos = Vec3_Add(pos, enemy->move.pos);
    }
    // The arguments evaluate in the order of the decompilation.
    const int32_t life = Ecl_GetIntArg(enemy, instr, 4);
    const int32_t item = Ecl_GetIntArg(enemy, instr, 5);
    const int32_t score = Ecl_GetIntArg(enemy, instr, 6);
    Enemy_SpawnWithVars(
        instr->args[0].i, pos, life, item, score, &enemy->script.state.vars);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_StartScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Anm_StartScript(
        &enemy->vm, Ecl_GetIntArg(enemy, instr, 0) + ECL_FIRST_SCRIPT);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_StartSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The original writes past its two sprites for a larger index.
    ASSERT(Ecl_GetIntArg(enemy, instr, 0) < ENEMY_SPRITE_COUNT);
    const int32_t script = Ecl_GetIntArg(enemy, instr, 1);
    if (script >= 0) {
        const int32_t index = Ecl_GetIntArg(enemy, instr, 0);
        ASSERT(index >= 0);
        Anm_StartScript(
            &enemy->vms[index],
            Ecl_GetIntArg(enemy, instr, 1) + ECL_FIRST_SCRIPT);
    } else {
        const int32_t index = Ecl_GetIntArg(enemy, instr, 0);
        ASSERT(index >= 0);
        enemy->vms[index].script_index = -1;
    }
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

ECL_STEP Ecl_InterruptScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->vm.pending_interrupt = (int16_t)Ecl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_InterruptSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t index = instr->args[0].i;
    ASSERT(index >= 0 && index < ENEMY_SPRITE_COUNT);
    enemy->vms[index].pending_interrupt = (int16_t)instr->args[1].i;
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetSpriteRotation(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->vm.rotation.z = Ecl_GetFloatArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetTrail(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The original also fills the strip vertices for ENEMY_TRAIL_STRIP,
    // which the draw fills again before it reads them.
    enemy->trail.flags = (uint8_t)instr->args[0].i;
    enemy->trail.count = (int16_t)Ecl_GetIntArg(enemy, instr, 1);
    enemy->trail.contact_count = (int16_t)Ecl_GetIntArg(enemy, instr, 2);
    enemy->trail.step = (int16_t)Ecl_GetIntArg(enemy, instr, 3);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SpawnEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The arguments evaluate in the order of the decompilation.
    const int32_t type = Ecl_GetIntArg(enemy, instr, 0);
    const int32_t count = Ecl_GetIntArg(enemy, instr, 1);
    const int32_t color = *Ecl_GetIntVar(enemy, instr, 2);
    Effect_Spawn((EFFECT_TYPE)type, enemy->move.pos, count, (uint32_t)color);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SpawnMovingEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const VEC3 velocity = {
        Ecl_GetFloatArg(enemy, instr, 3),
        Ecl_GetFloatArg(enemy, instr, 4),
        Ecl_GetFloatArg(enemy, instr, 5),
    };
    const int32_t type = Ecl_GetIntArg(enemy, instr, 0);
    const int32_t count = Ecl_GetIntArg(enemy, instr, 1);
    const int32_t color = *Ecl_GetIntVar(enemy, instr, 2);
    Effect_SpawnMoving(
        (EFFECT_TYPE)type, enemy->move.pos, velocity, count, (uint32_t)color);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetEffectColor(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float red = Ecl_GetFloatArg(enemy, instr, 0);
    const float green = Ecl_GetFloatArg(enemy, instr, 1);
    const float blue = Ecl_GetFloatArg(enemy, instr, 2);
    const float alpha = Ecl_GetFloatArg(enemy, instr, 3);
    Effect_SetColorScale(red, green, blue, alpha);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DropItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_ScatterItems(enemy, instr, true);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DropPointItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_ScatterItems(enemy, instr, false);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_DropItem(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Item_Spawn(
        enemy->move.pos, (ITEM_TYPE)Ecl_GetIntArg(enemy, instr, 0),
        ITEM_FALLING);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_ClearEnemies(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Enemy_ClearForBonus(ECL_CLEAR_BONUS, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_PlaySound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Sound_Queue(Ecl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_SetStageLabel(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Stage_JumpToLabel(Ecl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP Ecl_AddCherry(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Player_AddCherry(Ecl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}
