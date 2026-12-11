#include "th08/anm.h"
#include "th08/effect_pool.h"
#include "th08/enemy/ecl/vars.h"
#include "th08/enemy/pool.h"
#include "th08/gui.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "stg/random.h"

#define M_ORBIT_COLOR COLOR_ARGB(0xff, 0x60, 0x60, 0xd0)
#define M_AURA_EFFECT 0x20
#define M_AURA_YOUKAI 2
#define M_AURA_HUMAN 1
#define M_CLEAR_BONUS 8000
#define M_DROP_SPREAD 128.0f
#define M_FULL_POWER 128.0f
#define M_CLOCK_STEPS 12

// Selects how a follower takes its place by its leader.
typedef enum {
    M_FOLLOW_AT, // at the spawn's position
    M_FOLLOW_RELATIVE, // at the spawn's position from abs_pos
    M_FOLLOW_ATTACHED, // with its origin at its leader's pos
} M_FOLLOW;

static int32_t M_FirstScript(const ENEMY *const enemy)
{
    if (enemy->flags.use_stage_anm) {
        return ENEMY_STAGE_FIRST_SCRIPT;
    }
    return ENEMY_FIRST_SCRIPT;
}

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
// for a negative script, with the anm that use_stage_anm selects.
static void M_StartSpriteScript(
    ENEMY *const enemy, const ECL_INSTR *const instr)
{
    // The original writes past its two sprites for a larger index.
    ASSERT(EnemyEcl_GetIntArg(enemy, instr, 0) < ENEMY_SPRITE_COUNT);
    const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t index = EnemyEcl_GetIntArg(enemy, instr, 0);
    ASSERT(index >= 0);
    if (script >= 0) {
        Anm_StartScript(&enemy->vms[index], script + M_FirstScript(enemy));
    } else {
        enemy->vms[index].script_index = -1;
    }
}

static ENEMY *M_LastFollower(ENEMY *const enemy)
{
    ENEMY *last = enemy;
    if (enemy->followers.leader == nullptr
        && enemy->followers.next != nullptr) {
        while (last->followers.next != nullptr) {
            last = last->followers.next;
        }
    }
    return last;
}

// Starts the aura that follows the youkai state on enemy, at pos.
static void M_StartAura(ENEMY *const enemy, const int32_t type, const VEC3 pos)
{
    EFFECT *const aura =
        EffectPool_SpawnInOrder((EFFECT_TYPE)type, pos, 1, COLOR_WHITE);
    aura->vm.pending_interrupt =
        Player_IsYoukai() ? M_AURA_YOUKAI : M_AURA_HUMAN;
    if (enemy->index & 1) {
        aura->vm.rotation_speed.z = -aura->vm.rotation_speed.z;
    }
    enemy->attached_effect = aura;
}

// Spawns a follower of enemy with the subroutine of word 0, never a
// variable, at words 1 and 2 and the life, item and score of words 3 to
// 5. A follower follows the youkai state, is not shootable, and joins
// the end of the leader's list. A dead or released leader spawns none.
static void M_SpawnFollower(
    ENEMY *const enemy, const ECL_INSTR *const instr, const M_FOLLOW follow)
{
    ENEMY *const tail = M_LastFollower(enemy);
    ENEMY *child = nullptr;
    if (enemy->life > 0 && !enemy->flags.released) {
        VEC3 pos = {
            EnemyEcl_GetFloatArg(enemy, instr, 1),
            EnemyEcl_GetFloatArg(enemy, instr, 2),
            0.0f,
        };
        if (follow == M_FOLLOW_RELATIVE) {
            pos = Vec3_Add(pos, enemy->move.abs_pos);
        }
        const int32_t life = EnemyEcl_GetIntArg(enemy, instr, 3);
        const int32_t item = EnemyEcl_GetIntArg(enemy, instr, 4);
        const int32_t score = EnemyEcl_GetIntArg(enemy, instr, 5);
        child = EnemyPool_SpawnWithVars(
            instr->args[0].i, pos, life, item, score,
            &enemy->script.current->vars);
        if (g_EnemyPool->spawn_failed) {
            child = nullptr;
        }
    }
    if (child != nullptr) {
        const bool youkai = Player_IsYoukai();
        child->flags.follows_youkai = true;
        child->flags.youkai = youkai;
        child->draw_list = youkai ? ENEMY_DRAW_LOW : ENEMY_DRAW_HIGH;
        VEC3 aura_pos = child->move.pos;
        if (follow == M_FOLLOW_ATTACHED) {
            child->move.origin = enemy->move.pos;
            child->move.abs_pos = Vec3_Add(child->move.origin, child->move.pos);
            aura_pos = child->move.abs_pos;
        }
        child->flags.shootable = false;
        if (child->attached_effect == nullptr) {
            M_StartAura(child, M_AURA_EFFECT, aura_pos);
            child->attached_effect->vm.use_color2 = child->flags.shootable;
        }
        if (follow == M_FOLLOW_ATTACHED) {
            child->flags.pos_relative_to_leader = true;
        }
        child->followers.leader = enemy;
        tail->followers.next = child;
        child->followers.prev = tail;
        enemy->followers.count++;
    }
    Sound_PlayEffectAt(SOUND_EFFECT_OPTION, enemy->move.pos.x);
}

// Spawns with the subroutine of word 0, never a variable, at words 1 to 3
// and the life, item and score of words 4 to 6, with the variables of the
// running context.
static void M_Spawn(
    ENEMY *const enemy, const ECL_INSTR *const instr, const VEC3 base)
{
    if (enemy->life <= 0) {
        return;
    }
    VEC3 pos = {
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[1].f, 2),
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[2].f, 4),
        EnemyEcl_GetFloatOperand(enemy, instr, instr->args[3].f, 8),
    };
    pos = Vec3_Add(pos, base);
    const int32_t life = EnemyEcl_GetIntArg(enemy, instr, 4);
    const int32_t item = EnemyEcl_GetIntArg(enemy, instr, 5);
    const int32_t score = EnemyEcl_GetIntArg(enemy, instr, 6);
    EnemyPool_SpawnWithVars(
        instr->args[0].i, pos, life, item, score, &enemy->script.current->vars);
}

// Returns a random point within 64 of the enemy on each axis.
static VEC3 M_ScatterPos(const ENEMY *const enemy)
{
    VEC3 pos = enemy->move.pos;
    pos.x += Random_F32() * M_DROP_SPREAD - M_DROP_SPREAD / 2.0f;
    pos.y += Random_F32() * M_DROP_SPREAD - M_DROP_SPREAD / 2.0f;
    return pos;
}

ECL_STEP EnemyEcl_StartScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    enemy->flags.use_stage_anm = instr->opcode == ECL_OP_START_STAGE_SCRIPT;
    const int32_t script = EnemyEcl_GetIntArg(enemy, instr, 0);
    Anm_StartScript(&enemy->vm, script + M_FirstScript(enemy));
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
    enemy->flags.use_stage_anm = instr->opcode == ECL_OP_SET_STAGE_TURNS_FROM;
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
    enemy->flags.use_stage_anm = instr->opcode == ECL_OP_SET_STAGE_TURNS;
    return ECL_STEP_NEXT;
}

// Starts a sprite script with the anm the enemy used so far for opcode
// 57, and with the stage's for opcode 61; both then keep their anm.
ECL_STEP EnemyEcl_StartSpriteScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const bool stage = instr->opcode == ECL_OP_START_STAGE_SPRITE_SCRIPT;
    if (stage) {
        enemy->flags.use_stage_anm = true;
    }
    M_StartSpriteScript(enemy, instr);
    enemy->flags.use_stage_anm = stage;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StartExtraScript(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Anm_StartScript(&enemy->vm, enemy->turns.extra + M_FirstScript(enemy));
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

// Starts the aura of word 0 that follows the youkai state, ending the
// one before.
ECL_STEP EnemyEcl_SetAura(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (enemy->attached_effect != nullptr) {
        enemy->attached_effect->active = false;
    }
    const int32_t type = EnemyEcl_GetIntArg(enemy, instr, 0) + M_AURA_EFFECT;
    M_StartAura(enemy, type, enemy->move.abs_pos);
    return ECL_STEP_NEXT;
}

// Adds an orbit effect around the axis of words 1 to 3 that widens to
// the radius of word 4, none of them variables.
ECL_STEP EnemyEcl_AddOrbit(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    ASSERT(enemy->orbits.count >= 0 && enemy->orbits.count < ENEMY_ORBIT_COUNT);
    EFFECT *const effect =
        EffectPool_Spawn(EFFECT_ORBIT, enemy->move.pos, 1, M_ORBIT_COLOR);
    enemy->orbits.effects[enemy->orbits.count] = effect;
    effect->axis =
        (VEC3) { instr->args[1].f, instr->args[2].f, instr->args[3].f };
    enemy->orbits.radius = instr->args[4].f;
    enemy->orbits.count++;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SpawnFollower(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    M_FOLLOW follow = M_FOLLOW_AT;
    if (instr->opcode == ECL_OP_SPAWN_FOLLOWER_RELATIVE) {
        follow = M_FOLLOW_RELATIVE;
    } else if (instr->opcode == ECL_OP_SPAWN_FOLLOWER_ATTACHED) {
        follow = M_FOLLOW_ATTACHED;
    }
    M_SpawnFollower(enemy, instr, follow);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Spawn(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    VEC3 base = {};
    if (instr->opcode == ECL_OP_SPAWN_RELATIVE) {
        base = enemy->move.pos;
    }
    M_Spawn(enemy, instr, base);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ClearEnemies(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyPool_ClearForBonus(M_CLEAR_BONUS, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_HoldTimeline(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyPool_HoldSpawns(EnemyEcl_GetIntArg(enemy, instr, 0) != 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ReadUnused(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The original keeps it where nothing reads it.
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
        (EFFECT_TYPE)type, enemy->move.pos, count, (uint32_t)color);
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
        (EFFECT_TYPE)type, enemy->move.pos, velocity, count, (uint32_t)color);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DropItem(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t type = EnemyEcl_GetIntArg(enemy, instr, 0);
    ItemPool_Spawn(enemy->move.pos, (ITEM_TYPE)type, ITEM_FALLING);
    return ECL_STEP_NEXT;
}

// Drops word 0 items around the enemy: below full power a big power item
// then power items, else point items.
ECL_STEP EnemyEcl_DropItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t count = EnemyEcl_GetIntArg(enemy, instr, 0);
    for (int32_t i = 0; i < count; i++) {
        const VEC3 pos = M_ScatterPos(enemy);
        ITEM_TYPE type = ITEM_POINT;
        if (g_Session->player.power < M_FULL_POWER) {
            type = i == 0 ? ITEM_BIG_POWER : ITEM_POWER;
        }
        ItemPool_Spawn(pos, type, ITEM_FALLING);
    }
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_DropPointItems(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t count = EnemyEcl_GetIntArg(enemy, instr, 0);
    for (int32_t i = 0; i < count; i++) {
        ItemPool_Spawn(M_ScatterPos(enemy), ITEM_POINT, ITEM_FALLING);
    }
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
    Stage_JumpToLabel(EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_StartClock(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Gui_StartClock();
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_HideClock(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    Gui_HideClock();
    return ECL_STEP_NEXT;
}

// Moves the night clock on by one step, up to the end of the night.
ECL_STEP EnemyEcl_AdvanceClock(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (g_Session->night.clock >= M_CLOCK_STEPS) {
        return ECL_STEP_NEXT;
    }
    Sound_PlayEffect(SOUND_EFFECT_OK_LOUD);
    Session_AddClock(1);
    if (g_Session->night.clock == M_CLOCK_STEPS) {
        Gui_AdvanceClockToEnd();
    } else {
        Gui_AdvanceClock();
    }
    return ECL_STEP_NEXT;
}
