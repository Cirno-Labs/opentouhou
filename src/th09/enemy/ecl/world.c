#include "th09/anm.h"
#include "th09/effect_pool.h"
#include "th09/enemy/ecl/vars.h"
#include "th09/enemy/pool.h"
#include "th09/sound.h"
#include "th09/stage.h"

#include "core/base/assert.h"

#define M_CLEAR_BONUS 8000

static void M_SetTurns(ENEMY *const enemy, const int16_t turns[6])
{
    enemy->turns.still = turns[0];
    enemy->turns.left = turns[1];
    enemy->turns.right = turns[2];
    enemy->turns.still_from_left = turns[3];
    enemy->turns.still_from_right = turns[4];
    enemy->turns.extra = turns[5];
    enemy->flags.facing = ENEMY_FACING_UNSET;
}

// Starts script word 1 on sprite word 0 of the vms, or frees the sprite
// for a negative script, with the ANM that use_character_anm selects.
static void M_StartSpriteScript(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    // The original writes past its two sprites for a larger index.
    ASSERT(EnemyEcl_GetIntArg(enemy, instr, 0) < ENEMY_SPRITE_COUNT);
    if (EnemyEcl_GetIntArg(enemy, instr, 1) >= 0) {
        const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 1);
        const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
        ASSERT(index >= 0);
        Anm_StartScript(&enemy->vms[index], EnemyEcl_GetScript(enemy, script));
    } else {
        const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
        ASSERT(index >= 0);
        enemy->vms[index].script_index = -1;
    }
}

ECL_STEP EnemyEcl_StartScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.use_character_anm =
        instr->opcode == ECL_OP_START_CHARACTER_SCRIPT;
    const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 0);
    Anm_StartScript(&enemy->vm, EnemyEcl_GetScript(enemy, script));
    return ECL_STEP_NEXT;
}

// Sets the turning scripts to the six from word 0.
ECL_STEP EnemyEcl_SetTurnsFrom(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t first = EnemyEcl_GetIntArg(enemy, instr, 0);
    int16_t turns[6] = {};
    for (int32_t i = 0; i < 6; i++) {
        turns[i] = (int16_t)(first + i);
    }
    M_SetTurns(enemy, turns);
    enemy->flags.use_character_anm =
        instr->opcode == ECL_OP_SET_CHARACTER_TURNS_FROM;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetTurns(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    int16_t turns[6] = {};
    for (int32_t i = 0; i < 6; i++) {
        turns[i] = (int16_t)EnemyEcl_GetIntArg(enemy, instr, i);
    }
    M_SetTurns(enemy, turns);
    enemy->flags.use_character_anm =
        instr->opcode == ECL_OP_SET_CHARACTER_TURNS;
    return ECL_STEP_NEXT;
}

// Starts a sprite script with the ANM the enemy used so far for opcode
// 57, and with the character's for opcode 61; both then keep their ANM.
ECL_STEP EnemyEcl_StartSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const bool character =
        instr->opcode == ECL_OP_START_CHARACTER_SPRITE_SCRIPT;
    if (character) {
        enemy->flags.use_character_anm = true;
    }
    M_StartSpriteScript(enemy, instr);
    enemy->flags.use_character_anm = character;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StartExtraScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t script = EnemyEcl_GetScript(enemy, enemy->turns.extra);
    Anm_StartScript(&enemy->vm, script);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_InterruptScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->vm.pending_interrupt = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

// Interrupts sprite word 0 with word 1, neither of them a variable.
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

ECL_STEP EnemyEcl_SetMainSpriteOffset(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->flags.use_main_sprite_offset = (value & 1) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetDrawList(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->draw_list = (uint8_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

// Sets the trail from words 0 to 3, word 0 never a variable.
ECL_STEP EnemyEcl_SetTrail(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->trail.flags = (uint8_t)instr->args[0].i;
    enemy->trail.count = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 1);
    enemy->trail.contact_count = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 2);
    enemy->trail.step = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 3);
    return ECL_STEP_NEXT;
}

// Counts one more orbit effect, which th09 never starts, widening to the
// radius of word 4, never a variable.
ECL_STEP EnemyEcl_AddOrbit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(enemy->orbits.count >= 0 && enemy->orbits.count < ENEMY_ORBIT_COUNT);
    enemy->orbits.radius = instr->args[4].f;
    enemy->orbits.count++;
    return ECL_STEP_NEXT;
}

// Spawns from a living enemy with subroutine word 0 of the character's
// file, never a variable, at words 1 to 3 (from pos for opcode 94) and the
// life, item and score of words 4 to 6, with the variables of the running
// context.
ECL_STEP EnemyEcl_Spawn(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (enemy->life <= 0) {
        return ECL_STEP_NEXT;
    }
    VEC3 pos = {
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[1].f, 2),
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[2].f, 4),
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[3].f, 8),
    };
    if (instr->opcode == ECL_OP_SPAWN_RELATIVE) {
        pos = Vec3_Add(pos, enemy->move.pos);
    }
    const int32_t life = EnemyEcl_GetIntArg(enemy, instr, 4);
    const int32_t item = EnemyEcl_GetIntArg(enemy, instr, 5);
    const int32_t score = EnemyEcl_GetIntArg(enemy, instr, 6);
    EnemyPool_SpawnWithVars(
        enemy->side, ECL_FILE_CHARACTER, instr->args[0].i, pos, life, item,
        score, &enemy->script.current->vars);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearEnemies(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyPool_ClearForBonus(enemy->side, M_CLEAR_BONUS, 0);
    return ECL_STEP_NEXT;
}

// Reads a value that nothing reads, as opcode 163 does.
ECL_STEP EnemyEcl_HoldTimeline(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ReadUnused(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

// Spawns count effects of type in the color that word 2 names, read as a
// variable without its mask bit.
ECL_STEP EnemyEcl_SpawnEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The arguments evaluate in the order of the decompilation.
    const int32_t type = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t count = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t color = *EnemyEcl_GetIntVar(enemy, instr, 2);
    EffectPool_Spawn(
        enemy->side, (EFFECT_TYPE)type, enemy->move.pos, count,
        (uint32_t)color);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SpawnMovingEffect(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The arguments evaluate in the order of the decompilation.
    const VEC3 velocity = {
        EnemyEcl_GetFloatArg(enemy, instr, 3),
        EnemyEcl_GetFloatArg(enemy, instr, 4),
        EnemyEcl_GetFloatArg(enemy, instr, 5),
    };
    const int32_t type = EnemyEcl_GetIntArg(enemy, instr, 0);
    const int32_t count = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t color = *EnemyEcl_GetIntVar(enemy, instr, 2);
    EffectPool_SpawnMoving(
        enemy->side, (EFFECT_TYPE)type, enemy->move.pos, velocity, count,
        (uint32_t)color);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetItem(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->death.item = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetItemCounts(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->death.point_items = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->death.power_items = EnemyEcl_GetIntArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PlaySound(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t sound = EnemyEcl_GetIntArg(enemy, instr, 0);
    Sound_PlayEffectAt(sound, enemy->move.pos.x);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetStageLabel(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Stage_JumpToLabel(enemy->side, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

// Adds 1800 to a count of the session that nothing reads.
ECL_STEP EnemyEcl_AddUnusedTime(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    return ECL_STEP_NEXT;
}
