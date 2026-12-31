#include "th11/bomb.h"
#include "th11/bullet_pool.h"
#include "th11/laser_pool.h"
#include "th11/sound.h"

static void M_Start(BOMB *const bomb, const BOMB_INPUT *const input)
{
    bomb->pos = input->movement->pos;
    Sound_PlayEffect(SOUND_EFFECT_NEP_00);
    bomb->vm = Bomb_Spawn(33, bomb->pos);
    input->lose_capture();
    input->count_bomb();
}

// Returns whether a clear drops items: only while no spell card runs.
static bool M_Items(const BOMB_INPUT *const input)
{
    return !*input->spell_active;
}

static void M_ApplyEffects(BOMB *const bomb, const BOMB_INPUT *const input)
{
    const bool items = M_Items(input);
    const bool restricted = !items
        && *input->spell_id >= BULLET_RESTRICTED_SPELL_FIRST
        && *input->spell_id <= BULLET_RESTRICTED_SPELL_LAST;
    const float radius = restricted ? (float)(96.0 / 3.0) : 96.0f;
    BulletPool_ClearCircleWithRetaliation(
        bomb->pos, 96.0f, items, input->shots);
    input->clear_enemies_with_retaliation(bomb->pos, radius, items);
    // The enemy clear may end the spell card, so the lasers read it again.
    const uint32_t laser_flags =
        (M_Items(input) ? LASER_CLEAR_ITEMS : 0) | LASER_CLEAR_RETALIATION;
    LaserPool_ClearCircle(bomb->pos, 96.0f, laser_flags, true);
}

static bool M_Update(BOMB *const bomb, const BOMB_INPUT *const input)
{
    ANM_VM *const vm = Anm_Find(bomb->vm);
    if (vm == nullptr) {
        bomb->vm = 0;
    }
    input->set_invulnerable_frames(40);
    if (vm == nullptr) {
        return true;
    }
    bomb->strategy->apply_effects(bomb, input);
    if (bomb->timer.current >= 200) {
        if (bomb->timer.current == 200) {
            Sound_PlayEffect(SOUND_EFFECT_SLASH);
            Sound_StopEffect(SOUND_EFFECT_NEP_00);
            Anm_Interrupt(bomb->vm, 1);
        }
        bomb->radius += bomb->radius_step;
    }
    return false;
}

const BOMB_STRATEGY g_BombSuika = {
    .start = M_Start,
    .update = M_Update,
    .apply_effects = M_ApplyEffects,
};
