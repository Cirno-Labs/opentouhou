#include "th095/enemy/ecl/vars.h"
#include "th095/enemy/ecl/vm.h"
#include "th095/enemy/pool.h"
#include "th095/player.h"
#include "th095/sound.h"

// The bits of the flags words of opcodes 79 to 81; the others are kept
// in no flag that anything reads.
#define M_FLAG_NOT_COLLIDABLE 0x2
#define M_FLAG_HIDDEN 0x8
#define M_FLAG_STAYS_OFFSCREEN 0x10

// The scripts of bullet.anm that a photo pulse shows.
#define M_SCRIPT_PULSE 0x125

static void M_SetFlags(ENEMY *const enemy, const int32_t flags, bool on)
{
    if ((flags & M_FLAG_NOT_COLLIDABLE) != 0) {
        enemy->flags.collidable = !on;
    }
    if ((flags & M_FLAG_HIDDEN) != 0) {
        enemy->flags.hidden = on;
    }
    if ((flags & M_FLAG_STAYS_OFFSCREEN) != 0) {
        enemy->flags.stays_offscreen = on;
    }
}

ECL_STEP EnemyEcl_SetHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->hitbox_size.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->hitbox_size.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetExtraHitbox(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->extra_hitbox_size.x = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->extra_hitbox_size.y = EnemyEcl_GetFloatArg(enemy, instr, 1);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetFlags(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t flags = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->flags.collidable = (flags & M_FLAG_NOT_COLLIDABLE) == 0;
    enemy->flags.hidden = (flags & M_FLAG_HIDDEN) != 0;
    enemy->flags.stays_offscreen = (flags & M_FLAG_STAYS_OFFSCREEN) != 0;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_AddFlags(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    M_SetFlags(enemy, EnemyEcl_GetIntArg(enemy, instr, 0), true);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RemoveFlags(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    M_SetFlags(enemy, EnemyEcl_GetIntArg(enemy, instr, 0), false);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetMinShotDistance(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const float distance = EnemyEcl_GetFloatArg(enemy, instr, 0);
    enemy->min_shot_distance_squared = distance * distance;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetSlot(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t slot = EnemyEcl_GetIntArg(enemy, instr, 1);
    enemy->script.slots[slot] = (int16_t)EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetPhotoTarget(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    EnemyPool_SetPhotoTarget(enemy, EnemyEcl_GetIntArg(enemy, instr, 0));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetCaptureSub(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->script.capture_sub = (int16_t)instr->args[0].i;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t life = EnemyEcl_GetIntArg(enemy, instr, 0);
    enemy->max_life = life;
    enemy->life = life;
    enemy->phase_life = life;
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetPhaseLife(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    enemy->phase_life = EnemyEcl_GetIntArg(enemy, instr, 0);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_CallAtPhoto(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t slot = EnemyEcl_GetIntArg(enemy, instr, 0);
    ECL_SCRIPT *const script = &enemy->script;
    script->schedule_photos[slot] = EnemyEcl_GetIntArg(enemy, instr, 1);
    script->schedule_subs[slot] = EnemyEcl_GetIntArg(enemy, instr, 2);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ResetTimer(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    FrameTimer_Reset(&enemy->timer);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetPhotoMarker(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    ECL_MARKER *const marker = &enemy->script.marker;
    marker->shown = EnemyEcl_GetIntArg(enemy, instr, 0) != 0;
    FrameTimer_Set(&marker->timer, EnemyEcl_GetIntArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PhotoPulse(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *pc)
{
    const int32_t frames = EnemyEcl_GetIntArg(enemy, instr, 0);
    ECL_MARKER *const marker = &enemy->script.marker;
    FrameTimer_Set(&marker->pulse_timer, frames);
    FrameTimer_Set(&marker->pulse_duration, frames);
    const VEC3 at = Player_ToScreen(enemy->pos);
    marker->pulse_vm = Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_PULSE, at);
    Sound_PlayEffect(SOUND_EFFECT_NICE);
    return ECL_STEP_NEXT;
}
