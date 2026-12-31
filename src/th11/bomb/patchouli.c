#include "th11/bomb.h"
#include "th11/bullet_pool.h"
#include "th11/laser_pool.h"
#include "th11/sound.h"

static const int32_t m_Scripts[] = { 48, 50, 52, 54, 56 };

static ANM_VM *M_FindChild(BOMB *const bomb, const int32_t script)
{
    ANM_VM *vm = Anm_Find(bomb->vm);
    if (vm == nullptr) {
        bomb->vm = 0;
    }
    for (; vm != nullptr; vm = vm->next_child) {
        if (vm->script_index == script) {
            return vm;
        }
    }
    return nullptr;
}

static VEC3 M_GetPosition(const ANM_VM *const vm)
{
    VEC3 pos = Vec3_Add(Vec3_Add(vm->pos, vm->pos_offset), vm->origin);
    pos.x = (float)(pos.x - 224.0);
    pos.y = (float)(pos.y - 16.0);
    return pos;
}

static void M_Start(BOMB *const bomb, const BOMB_INPUT *const input)
{
    bomb->pos = input->movement->pos;
    bomb->vm = Bomb_Spawn(47, bomb->pos);
    input->lose_capture();
    input->count_bomb();
}

static void M_ApplyEffects(BOMB *const bomb, const BOMB_INPUT *const input)
{
    for (int32_t i = 0; i < 5; i++) {
        ANM_VM *const child = M_FindChild(bomb, m_Scripts[i]);
        if (child != nullptr) {
            const VEC3 center = M_GetPosition(child);
            Bomb_ClearCircle(input, center, child->scale_y);
            LaserPool_ClearCircle(
                center, child->scale_y,
                (~*input->spell_flags) & BULLET_SPELL_RUNNING, true);
        }
    }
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
    const int32_t frame = bomb->timer.current;
    if (frame % 10 == 0 && frame < 50 && frame > 1) {
        Sound_PlayEffectAt(SOUND_EFFECT_SLASH, bomb->pos.x);
    }
    bomb->strategy->apply_effects(bomb, input);
    bomb->radius = vm->scale_y;
    return false;
}

static int32_t M_CalcDamage(
    BOMB *const bomb, const VEC3 pos, const VEC3 full_size)
{
    int32_t damage = 0;
    for (int32_t i = 0; i < 5; i++) {
        const ANM_VM *const child = M_FindChild(bomb, m_Scripts[i]);
        if (child != nullptr) {
            const VEC3 world = M_GetPosition(child);
            const float dx = pos.x - world.x;
            const float dy = pos.y - world.y;
            if (dx * dx + dy * dy < child->scale_y * child->scale_y) {
                damage += 20;
            }
        }
    }
    return damage;
}

const BOMB_STRATEGY g_BombPatchouli = {
    .start = M_Start,
    .update = M_Update,
    .apply_effects = M_ApplyEffects,
    .calc_damage = M_CalcDamage,
};
