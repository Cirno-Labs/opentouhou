#include "th11/bomb.h"
#include "th11/sound.h"

static void M_Start(BOMB *const bomb, const BOMB_INPUT *const input)
{
    bomb->pos = (VEC3) { 0.0f, 224.0f, 0.0f };
    Sound_PlayEffect(SOUND_EFFECT_NEP_00);
    bomb->vm = Anm_Spawn(
        ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT, 35, PLAYER_SHOT_LAYER);
    bomb->auxiliary_vm = Anm_Spawn(
        ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT, 36, PLAYER_SHOT_LAYER);
    input->lose_capture();
    Anm_StartScript(input->movement->primary, PLAYER_ANM_SLOT, 26);
    input->set_player_flags(0, PLAYER_FLAG_SPARED);
    Player_ResetPreviousStep(input->movement);
    input->count_bomb();
}

static bool M_Update(BOMB *const bomb, const BOMB_INPUT *const input)
{
    if (Anm_Find(bomb->vm) == nullptr) {
        bomb->vm = 0;
        Anm_StartScript(input->movement->primary, PLAYER_ANM_SLOT, 0);
        input->set_player_flags(PLAYER_FLAG_SPARED, 0);
        Player_ResetPreviousStep(input->movement);
        input->set_invulnerable_frames(40);
        return true;
    }
    if (bomb->timer.current >= 180) {
        if (bomb->timer.current == 180) {
            Sound_PlayEffect(SOUND_EFFECT_SLASH);
            Sound_StopEffect(SOUND_EFFECT_NEP_00);
            Player_AddDamageCircle(
                input->shots, bomb->pos, 32.0f, 10.0f, 30, 50);
        }
        bomb->strategy->apply_effects(bomb, input);
        bomb->radius = bomb->radius_step + bomb->radius;
    }
    return false;
}

const BOMB_STRATEGY g_BombYukari = {
    .start = M_Start,
    .update = M_Update,
    .apply_effects = Bomb_ApplyEffects,
};
